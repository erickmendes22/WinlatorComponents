# SPDX-License-Identifier: MIT
"""Apply after pinned ER16 patches, before building either target."""
from pathlib import Path
import shutil
here = Path(__file__).resolve().parent
vk = Path("src/freedreno/vulkan")
def edit(name, old, new):
    p = vk/name
    s = p.read_text()
    if s.count(old) != 1:
        raise ValueError((name,old,s.count(old)))
    p.write_text(s.replace(old,new))

shutil.copyfile(here/"er19.h",vk/"er19.h")
edit("tu_util.cc","info->chip != A8XX","(info->chip != A8XX && info->chip != A7XX)")
edit("er16_tiling.h","(h ^ (h >> 11) ^ (h >> 22)) & 31",
     "(h ^ (full_pixels >> 12) ^ (full_pixels >> 17) ^ ((avoid_pixels >> 10) << 1) ^ (align_w >> 2) ^ (width >> 8) ^ (height >> 8)) & 31")
edit("tu_util.cc","   if (cache.get(key, fb->tiling)) {","""   static thread_local unsigned misses, bypass;
   if (bypass) {
      --bypass;
      tu_framebuffer_init_tiling_config_uncached(fb, device, pass);
      return;
   }
   if (cache.get(key, fb->tiling)) {
      misses = 0;""")
edit("tu_util.cc","   // Runtime debug flags","""   if (++misses >= 24) {
      misses = 0;
      bypass = 509;
   }
   // Runtime debug flags""")

from pathlib import Path
import textwrap
p=Path('src/freedreno/vulkan/tu_pass.cc')
s=p.read_text()
a=s.index('   for (enum tu_gmem_layout layout =',s.index('tu_render_pass_gmem_config('))
b=s.index('      /* log2(gmem_align',a)
c=s.index('      /* TODO: this algorithm',b)
assert s[a:c].count('cpp_total')==3
# Attachment lifetimes, alignments and bytes per pixel are invariant.
# The CCU layout has a separate budget and must still assign its own offsets.
plan=textwrap.indent(textwrap.dedent(s[b:c]),'   ').replace('cpp_total','plan_cpp')
s=s[:a]+'   // ER18: construct the attachment plan once for both CCU layouts.\n'+plan+s[a:b]+'      uint32_t cpp_total = plan_cpp;\n'+s[c:]
p.write_text(s)

from pathlib import Path
p = Path("src/freedreno/vulkan/tu_pipeline.cc")
s = p.read_text()
start = "      if (builder->device->physical_device->info->chip == 8 &&"
stop = "         fs.er6_single = true;"
if s.count(start) != 1 or s.count(stop) != 1:
    raise ValueError("unexpected ER18 pipeline guard")
a = s.index(start)
b = s.index(stop, a)
guard = s[a:b].replace("->chip == 8 &&", "->chip == 7 && chip_id == 0x43051401 &&")
if "vk_render_pass_state_has_attachment_info" not in guard or "VK_SAMPLE_COUNT_1_BIT" not in guard:
    raise ValueError("incomplete ER18 pipeline guard")
vertex = """         const unsigned n = g.rp->color_attachment_count;
         const bool shadow = n == 0 &&
            g.rp->depth_attachment_format == VK_FORMAT_D16_UNORM;
         const bool geometry = n >= 3 && n <= 8 && g.cal &&
            !BITSET_TEST(g.dynamic, MESA_VK_DYNAMIC_COLOR_ATTACHMENT_MAP) &&
            vk_color_attachment_location_state_is_identity(g.cal);
         keys[MESA_SHADER_VERTEX].er11_vertex_opt =
            (shadow || geometry) && stage_infos[MESA_SHADER_VERTEX] &&
            !stage_infos[MESA_SHADER_TESS_CTRL] &&
            !stage_infos[MESA_SHADER_TESS_EVAL] &&
            !stage_infos[MESA_SHADER_GEOMETRY];
      }
"""
p.write_text(s[:a] + guard + vertex + s[a:])

# Keep Gen1's three-RT path unchanged (secondary cutouts regress).
p = "tu_pipeline.cc"
edit(p, '#include "er11_lrz.h"', '#include "er11_lrz.h"\n#include "er19.h"')
edit(p, "chip_id == 0x44050a31 && n == 0", "er19::tested8(chip_id) && n == 0")
edit(p, """         // The A830 trial lost issue slots to SS/SY stalls in five
         // secondary cutouts. Enable only the tested A840 chip ID.
         const bool fixed_exports =
            chip_id == 0x44050a31 &&""","""         const bool fixed_exports =
            er19::tested8(chip_id) &&""")
edit(p, "fs.er11_sat_exports = fixed_exports &&", "fs.er11_sat_exports = fixed_exports && !er19::small8(chip_id) &&")
p = "tu_autotune.cc"
edit(p, '#include "er11_modes.h"', '#include "er11_modes.h"\n#include "er19.h"')
edit(p, "algorithm algo = device->physical_device->info->chip == 8 ?", "algorithm algo = er19::unified(device->physical_device->info->chip) ?")
edit(p, "      profiled_algo(uint64_t hash)", """      void initialize_prior(unsigned value) {
         sysmem_probability.store(value, std::memory_order_relaxed);
      }
      profiled_algo(uint64_t hash)""")
edit(p,"   return rp_history_handle(history.first->second);","""   const auto *gpu = device->physical_device;
   history.first->second.profiled.initialize_prior(er19::prior(
      gpu->info->chip, uint32_t(gpu->dev_id.chip_id), gpu->usable_gmem_size_gmem));
   return rp_history_handle(history.first->second);""")
edit(p,"      *ptr++ = framebuffer->layers;","""      *ptr++ = framebuffer->layers;
      *ptr++ = er19::bucket(cmd->state.rp.drawcall_count);""")
edit(p,"size_t data_count = 3 +","size_t data_count = 4 +")
edit(p,"3 + (5 * (sizeof(packed_att_properties)", "4 + (5 * (sizeof(packed_att_properties)")
edit("er11_modes.h","w != 1280 || h != 720", "w < 320 || h < 180 || w <= h")
s=(vk/p).read_text()
a=s.index("      if (config.is_enabled(algorithm::PROFILED) && pass->attachment_count")
b=s.index("      return std::nullopt;",a)
s=s[:a]+"""      const auto *gpu = device->physical_device;
      if (config.is_enabled(algorithm::PROFILED) && can_early_return &&
          er19::unified(gpu->info->chip) && framebuffer->layers == 1 &&
          rp_state->drawcall_count >= 5 && rp_state->drawcall_count <= 40 &&
          !cmd_state->per_layer_render_area && cmd_state->attachments &&
          pass->attachment_count && pass->attachment_count <= 6 &&
          pass->subpass_count == 1 && !pass->has_fdm && !pass->has_msrtss) {
         const auto &sub = pass->subpasses[0];
         if (sub.samples != VK_SAMPLE_COUNT_1_BIT || sub.multiview_mask ||
             sub.input_count || sub.resolve_count || sub.unresolve_count ||
             sub.resolve_depth_stencil || sub.custom_resolve ||
             sub.feedback_loop_color || sub.feedback_loop_ds ||
             sub.raster_order_attachment_access)
            return std::nullopt;
         unsigned loaded = 0, stored = 0, kept = 0;
         for (unsigned i = 0; i < pass->attachment_count; ++i) {
            const auto &att = pass->attachments[i];
            if (!cmd_state->attachments[i] || att.clear_mask ||
                att.samples != VK_SAMPLE_COUNT_1_BIT)
               return std::nullopt;
            loaded += att.load;
            stored += att.store;
            kept += att.load && att.store;
         }
         const auto extent = cmd_state->attachments[0]->vk.extent;
         const unsigned w = extent.width, h = extent.height;
         const unsigned draws = rp_state->drawcall_count;
         const bool hdr = er11_hdr_resume(pass, w, h, draws);
         if (er19::resume(gpu->info->chip, uint32_t(gpu->dev_id.chip_id),
                          draws, w, h, pass->gmem_pixels[0], pass->attachment_count,
                          loaded, stored, kept, hdr,
                          pass->attachments[0].format == VK_FORMAT_D16_UNORM, false)) {
            early_return_reason = "ER19 short resume";
            return render_mode::SYSMEM;
         }
      }
"""+s[b:]
(vk/p).write_text(s)
edit(p,"""       device->physical_device->info->chip == 8 && framebuffer->layers == 1 &&
       ((framebuffer->width == 1280 && framebuffer->height == 720) ||
        (framebuffer->width == 4096 && framebuffer->height == 4096)))""","""       er19::unified(device->physical_device->info->chip) && framebuffer->layers == 1 &&
       !cmd_state->per_layer_render_area && framebuffer->width >= 320 && framebuffer->height >= 180)""")

# The pinned recipe's literal A810 match predates has_ray_intersection.
# Check the actual profile boundaries, including the shared A812 aliases.
table = vk.parent / "common" / "freedreno_devices.py"
src = table.read_text()
i = src.index('GPUId(chip_id=0x44010000,')
j = src.index('add_gpus([', i)
block = src[i:j]
if '0x44010200,' not in block or 'a8xx_vpc_cache_sm' not in block:
    raise ValueError('Unexpected A810/812 profile')
field = '            has_fs_tex_prefetch = False,'
if 'disable_gmem = True,' not in block:
    if block.count(field) != 1:
        raise ValueError('A810/812 GPUProps changed')
    block = block.replace(field,field+'\n            disable_gmem = True,')
    src = src[:i] + block + src[j:]
    table.write_text(src)
compile(src,str(table),'exec')
for chip in ('0x44010000','0x44010200','0x44030a20','0x44050001','0x44050a31','0x44051431'):
    pos = src.lower().index('chip_id=' + ('0xffff44050a31' if chip=='0x44050a31' else chip) + ',')
    profile = src[pos:src.index('    ))',pos)]
    if ('disable_gmem = True,' in profile) != (chip in ('0x44010000','0x44010200','0x44030a20')):
        raise ValueError('Unexpected GMEM availability on '+chip)
print('ER19 verified GMEM restrictions for A810/A812/A829 and auto modes for A830/A840/A850')
