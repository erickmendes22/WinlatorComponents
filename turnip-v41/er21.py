# SPDX-License-Identifier: MIT
"""Build the original Gen7 path and the Gen8 path in the same ICD."""
from pathlib import Path
import sys
vk = Path('src/freedreno/vulkan')
def edit(name, old, new):
    p=vk/name
    s=p.read_text()
    if s.count(old)!=1: raise ValueError((name,old,s.count(old)))
    p.write_text(s.replace(old,new))

def region(name, start, end):
    s=(vk/name).read_text()
    a=s.index(start)
    return s[a:s.index(end,a)]

# Capture the pinned Mesa layout planner before ER18 hoists its allocations.
plan='static void\ntu_render_pass_gmem_config('
snapshot=Path(sys.argv[2])/'er17-planner.inc'
if sys.argv[1]=='capture':
    snapshot.write_text(region('tu_pass.cc',plan,'\n}\n')+'\n}\n')
    sys.exit()
orig=snapshot.read_text().replace('tu_render_pass_gmem_config(', 'er17_render_pass_gmem_config(')
edit('tu_pass.cc',plan,orig+'\n'+plan)
p='tu_pass.cc'
prefix=region(p,plan,'   if (pass->attachment_count == 0)')
edit(p,prefix,prefix+'''   if (phys_dev->info->chip == 7) {
      er17_render_pass_gmem_config(pass, phys_dev);
      return;
   }

''')
# ER17 uses the same collision and bypass rules as ER19. Restore the
# original vertex path instead of enabling ER18's A750-only pass.
p='tu_pipeline.cc'
edit(p,region(p,'      if (builder->device->physical_device->info->chip == 7 && chip_id == 0x43051401',
                '      if (builder->device->physical_device->info->chip == 8 &&'),'')
# Keep the fragment transformation independent of vertex selection.
edit(p,'fs.er11_sat_exports = er20_three && !er19::small8(chip_id);',
     'fs.er11_sat_exports = er20_three && (!er19::small8(chip_id) || chip_id == 0x44050100u);')
edit(p,'(fs.er11_sat_exports || fs.er11_shadow_opt ||\n             (er20_three && er20::target(chip_id)))',
     # ER19 enabled only the D16 vertex pass on A830. Keep ER21 cutouts on A831.
     '''(fs.er11_shadow_opt ||
             (fs.er11_sat_exports && chip_id != 0x44050000u && chip_id != 0x44050001u))''')
p='tu_shader.cc'
# Also reject the pass at consumption on Gen7, including cached keys.
edit(p,'if (nir->info.stage == MESA_SHADER_VERTEX && key->er11_vertex_opt)',
     '''if (nir->info.stage == MESA_SHADER_VERTEX && key->er11_vertex_opt &&
       dev->physical_device->info->chip == 8)''')
edit(p,'#include "er11_sat.h"', '#include "er11_sat.h"\n#include "er20.h"')
for stage in ['stage','nir->info.stage']:
    old='if ('+stage+' == MESA_SHADER_FRAGMENT && key->er11_sat_exports)'
    edit(p,old,old[:-1]+''' &&
       (nir->info.fs.uses_discard ||
        !er20::target(uint32_t(dev->physical_device->dev_id.chip_id))))''')

p='tu_autotune.cc'
# Cache overrides, not the first GPU's defaults. PREFER_SYSMEM still
# respects compulsory GMEM, explicit debug modes and preemption.
edit(p,'''   static config_t at_config;
   std::call_once(once, [&] {
      algorithm algo = er19::unified(device->physical_device->info->chip) ?
         algorithm::PROFILED : algorithm::DEFAULT;''','''   static config_t at_config;
   static bool use_default = false;
   std::call_once(once, [&] {
      algorithm algo = algorithm::DEFAULT;''')
edit(p,'      if (!algo_strv.empty()) {','      use_default = algo_strv.empty();\n      if (!algo_strv.empty()) {')
edit(p,'   return at_config;','''   if (use_default) {
      const auto *gpu = device->physical_device;
      const unsigned gen = gpu->info->chip;
      const uint32_t id = uint32_t(gpu->dev_id.chip_id);
      const algorithm mode = (gen == 7 || (gen == 8 && er20::target(id))) ?
         algorithm::PREFER_SYSMEM : gen == 8 ? algorithm::PROFILED : algorithm::DEFAULT;
      return config_t(mode, static_cast<uint8_t>(at_config.flags_er21()));
   }
   return at_config;''')
edit(p,'   constexpr bool set_algo(algorithm a)','   constexpr uint8_t flags_er21() const { return mod_flags; }\n\n   constexpr bool set_algo(algorithm a)')
edit(p,region(p,'      if (er20::target(uint32_t(gpu->dev_id.chip_id)) &&','      if (config.is_enabled(algorithm::PROFILED) && can_early_return &&'),'')
edit(p,'er19::unified(gpu->info->chip) && framebuffer','gpu->info->chip == 8 && framebuffer')
edit(p,'er19::unified(device->physical_device->info->chip) && framebuffer','device->physical_device->info->chip == 8 && framebuffer')
edit(p,'      *ptr++ = er19::bucket(cmd->state.rp.drawcall_count);','      if (cmd->device->physical_device->info->chip == 8)\n         *ptr++ = er19::bucket(cmd->state.rp.drawcall_count);')
edit(p,'   size_t data_count = 4 +','   size_t data_count = (cmd->device->physical_device->info->chip == 8 ? 4 : 3) +')
edit('er19.h','if (gen == 7) return usable && usable <= (3u<<20) ? 65 : 50;', 'if (gen == 7) return 50;')
# No extra command-buffer queries, history handles, or timing allocations.
edit(p,'   uint8_t er20_kind = 2;\n   bool er20_sample = false;\n','')
edit(p,region(p,'         static thread_local er20::Stats timings;', '         if (entry.sysmem) {'),'')
edit(p,region(p,'void\ntu_autotune::observe_er20(', 'tu_autotune::render_mode\ntu_autotune::get_optimal_mode('),'')
edit('tu_autotune.h','   void observe_er20(struct tu_cmd_buffer *cmd, rp_ctx_t *ctx, bool sysmem);\n','')
edit('tu_cmd_buffer.cc','''   if constexpr (CHIP == A7XX || CHIP == A8XX)
      cmd_buffer->device->autotune->observe_er20(cmd_buffer, &rp_ctx, er20_sys);''','''   if constexpr (CHIP == A7XX || CHIP == A8XX) {
      static thread_local unsigned count, sys;
      sys += er20_sys;
      if (++count == 65536) {
         fprintf(stderr, "ER21 recorded SYSMEM=%u GMEM=%u\\n", sys, count - sys);
         count = sys = 0;
      }
   }''')
