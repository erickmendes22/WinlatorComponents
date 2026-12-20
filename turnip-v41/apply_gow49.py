# SPDX-License-Identifier: MIT
from pathlib import Path
from shutil import copyfile
root=Path('src/freedreno/vulkan')
copyfile(Path(__file__).with_name('gow49.h'),root/'gow49.h')

def change(s,a,b):
    assert s.count(a)==1,(a,s.count(a))
    return s.replace(a,b)

p=root/'tu_autotune.cc'
s='#include "gow49.h"\n'+p.read_text()
s=change(s,'   std::atomic<uint32_t> refcount = 0; /* Reference count to prevent deletion when active. */',
'''   std::atomic<unsigned> gow49_family{0};
   std::atomic<uint32_t> refcount = 0; /* Reference count to prevent deletion when active. */''')
s=change(s,'   bool can_early_return = !config.test(mod_flag::PREEMPT_OPTIMIZE);',
'''   bool can_early_return = !config.test(mod_flag::PREEMPT_OPTIMIZE);
   unsigned family49 = 0;
   if (pass->subpass_count == 1 && pass->subpasses[0].color_count == 5) {
      static thread_local unsigned seen49;
      const auto &sp49 = pass->subpasses[0];
      if (++seen49 <= 8 || (seen49 & 8191u) == 0)
         fprintf(stderr, "GOW49 MRT5 seen=%u draws=%u attachments=%u slots=%u unused=%d ds=%u feedback=%d\\n",
                 seen49,rp_state->drawcall_count,pass->attachment_count,sp49.resolve_count,
                 int(gow49::unused_slots(sp49.resolve_attachments,sp49.resolve_count)),
                 sp49.depth_stencil_attachment.attachment,int(sp49.feedback_loop_color || sp49.feedback_loop_ds));
   }
   if (can_early_return && config.is_enabled(algorithm::PROFILED) &&
       !cmd_state->per_layer_render_area && pass->subpass_count == 1 &&
       !pass->subpasses[0].custom_resolve && !pass->subpasses[0].resolve_depth_stencil &&
       gow49::unused_slots(pass->subpasses[0].resolve_attachments, pass->subpasses[0].resolve_count) &&
       gow49::unused_slots(pass->subpasses[0].unresolve_attachments, pass->subpasses[0].unresolve_count) &&
       !pass->subpasses[0].feedback_loop_color && !pass->subpasses[0].feedback_loop_ds &&
       !pass->subpasses[0].raster_order_attachment_access &&
       pass->subpasses[0].depth_stencil_attachment.attachment < pass->attachment_count &&
       pass->attachments[pass->subpasses[0].depth_stencil_attachment.attachment].format == VK_FORMAT_D32_SFLOAT_S8_UINT)
      family49 = gow49::family(device->physical_device->info->chip, framebuffer->width,
         framebuffer->height, framebuffer->layers, pass->subpasses[0].color_count,
         pass->attachment_count, rp_state->drawcall_count);''')
s=change(s,'      if (config.is_enabled(algorithm::PROFILED) && pass->attachment_count &&',
'''      if (gow49::direct49(pass,family49,rp_state->drawcall_count)) {
         static thread_local unsigned direct49;
         if ((++direct49 & 4095u)==1)
            fprintf(stderr,"GOW49b directMRT=%u draws=%u\\n",direct49,rp_state->drawcall_count);
         early_return_reason = "GOW49b preserved MRT5";
         return render_mode::SYSMEM;
      }
      if (family49) return std::nullopt;
      if (config.is_enabled(algorithm::PROFILED) && pass->attachment_count &&''')
s=change(s,'   rp_history &history = *history_handle;',
'''   rp_history &history = *history_handle;
   if (family49) {
      history.gow49_family.store(family49, std::memory_order_relaxed);
      static thread_local unsigned batches49[6]{};
      if ((++batches49[family49] & 8191u) == 1)
         fprintf(stderr,"GOW49 fix1 target=%u eligible=%u draws=%u hash=%llx\\n",
                 family49,batches49[family49],rp_state->drawcall_count,(unsigned long long)history.hash);
   }''')
s=change(s,'         sysmem_probability.store(sysmem_prob, std::memory_order_relaxed);',
'''         unsigned family49 = history.gow49_family.load(std::memory_order_relaxed);
         if (family49 && !locked && !immediate && sysmem_ema.count >= 8 && gmem_ema.count >= 8) {
            sysmem_prob = gow49::probability(sysmem_prob, sysmem_ema.get(), gmem_ema.get(),
                                             sysmem_ema.count, gmem_ema.count);
            static thread_local unsigned reports49[6]{};
            unsigned seq49 = ++reports49[family49];
            if (seq49 <= 8 || (seq49 & 2047u) == 0)
               fprintf(stderr, "GOW49 timing target=%u hash=%llx sys_us=%llu gmem_us=%llu sys_pct=%u\\n",
                       family49,(unsigned long long)history.hash,
                       (unsigned long long)ticks_to_us(sysmem_ema.get()),
                       (unsigned long long)ticks_to_us(gmem_ema.get()),sysmem_prob);
         }
         sysmem_probability.store(sysmem_prob, std::memory_order_relaxed);''')
p.write_text(s)

copyfile(Path(__file__).with_name('gow49_nir.h'),root/'gow49_nir.h')
p=root/'tu_shader.cc'
s='#include "gow49.h"\n'+p.read_text()
s=change(s,'#include "tu_shader.h"','#include "tu_shader.h"\n#include "gow49_nir.h"')
s=change(s,'   unsigned shadow_samples = 0;', '''   unsigned shadow_samples = 0;
   if (nir->info.stage == MESA_SHADER_FRAGMENT && key->gow47) {
      const unsigned span = gow49::texture49(nir);
      static thread_local unsigned hits49;
      if (span && ++hits49<=16)
         fprintf(stderr,"GOW49b groupedTex=%u\\n",span);
   }
   if (nir->info.stage == MESA_SHADER_COMPUTE && nir->info.workgroup_size[0] == 64 &&
       nir->info.workgroup_size[1] == 1 && nir->info.workgroup_size[2] == 1) {
      unsigned fetch49 = 0, lod49 = 0, writes49 = 0;
      nir_foreach_block(block, nir_shader_get_entrypoint(nir)) {
         nir_foreach_instr(ins, block) {
            if (ins->type == nir_instr_type_tex) {
               auto op = nir_instr_as_tex(ins)->op;
               fetch49 += op == nir_texop_txf;
               lod49 += op == nir_texop_txl;
            } else if (ins->type == nir_instr_type_intrinsic) {
               writes49 += nir_instr_as_intrinsic(ins)->intrinsic == nir_intrinsic_bindless_image_store;
            }
         }
      }
      const unsigned span49 = gow49::distance(fetch49,lod49,writes49);
      if (span49) {
         bool changed49 = nir_opt_group_loads(nir,nir_group_all,span49);
         const unsigned eliminated49 = gow49::local49(nir,dev->compiler->info->threadsize_base);
         if (eliminated49)
            fprintf(stderr,"GOW49b sharedRemoved=%u\\n",eliminated49);
         static thread_local unsigned variants49;
         if (++variants49 <= 24)
            fprintf(stderr,"GOW49 compute fetch=%u lod=%u writes=%u span=%u moved=%d\\n",
                    fetch49,lod49,writes49,span49,int(changed49));
      }
   }''')
p.write_text(s)
