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
   std::atomic<bool> thin59{false};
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
'''      // Allow actual pass timestamps to override ER4/ER6 heuristics.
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
         bool confident59 = false;
         if (family49 && !locked && !immediate && sysmem_ema.count >= 8 && gmem_ema.count >= 8) {
            sysmem_prob = gow49::probability(sysmem_prob, sysmem_ema.get(), gmem_ema.get(),
                                             sysmem_ema.count, gmem_ema.count);
            sysmem_prob = gow49::mrt54(family49, sysmem_prob, sysmem_ema.get(),
                gmem_ema.get(), sysmem_ema.count, gmem_ema.count);
            sysmem_prob=gow49::depth64(family49,sysmem_prob,sysmem_ema.get(),
                gmem_ema.get(),sysmem_ema.count,gmem_ema.count);
            confident59 = family49==5 && sysmem_prob==99 && sysmem_ema.get()>0 &&
               gmem_ema.get()>sysmem_ema.get() &&
               gmem_ema.get()-sysmem_ema.get()>sysmem_ema.get()/4;
            static thread_local unsigned reports49[6]{};
            unsigned seq49 = ++reports49[family49];
            if (seq49 <= 8 || (seq49 & 2047u) == 0)
               fprintf(stderr, "GOW49 timing target=%u hash=%llx sys_us=%llu gmem_us=%llu sys_pct=%u\\n",
                       family49,(unsigned long long)history.hash,
                       (unsigned long long)ticks_to_us(sysmem_ema.get()),
                       (unsigned long long)ticks_to_us(gmem_ema.get()),sysmem_prob);
         }
         history.thin59.store(confident59, std::memory_order_relaxed);
         sysmem_probability.store(sysmem_prob, std::memory_order_relaxed);''')
s=change(s,'         bool select_sysmem = (draw % PROBABILITY_MAX) < l_sysmem_probability;',
'''         const auto roll59 = draw;
         bool select_sysmem = (roll59 % PROBABILITY_MAX) < l_sysmem_probability;
         if (history.gow49_family.load(std::memory_order_relaxed)==5) {
            static thread_local unsigned passes59, eligible59, avoided59, tiles59;
            ++passes59;
            if (l_sysmem_probability==99 && history.thin59.load(std::memory_order_relaxed)) {
               ++eligible59;
               if (!select_sysmem && ((roll59 / PROBABILITY_MAX) % 16) != 0) {
                  ++avoided59;
                  select_sysmem=true;
               }
            }
            tiles59+=!select_sysmem;
            if (passes59==2048) {
               fprintf(stderr,"GOW59D_MRT5 passes=%u eligible=%u avoided=%u tiles=%u\\n",
                       passes59,eligible59,avoided59,tiles59);
               passes59=eligible59=avoided59=tiles59=0;
            }
         }''')
p.write_text(s)

def insert53(name,old,new):
    path=root/name
    path.write_text(change(path.read_text(),old,new))
insert53('tu_shader.h','   uint8_t version;', '   uint8_t version;\n   bool gow53_vertex_only;')
anchor='   tu_hash_shaders(pipeline_blake3, builder->create_flags, stage_infos, nir,'
insert53('tu_pipeline.cc',anchor,"""   // This bit is part of the hashed key. Never specialize a library
   // or a pipeline which could acquire a fragment consumer at link time.
   keys[MESA_SHADER_VERTEX].gow53_vertex_only =
      builder->device->physical_device->info->chip == A8XX &&
      builder->active_stages == VK_SHADER_STAGE_VERTEX_BIT &&
      builder->create_info->stageCount == 1 && stage_infos[MESA_SHADER_VERTEX] &&
      !builder->num_libraries &&
      !(builder->create_flags & (VK_PIPELINE_CREATE_2_LIBRARY_BIT_KHR |
         VK_PIPELINE_CREATE_2_RETAIN_LINK_TIME_OPTIMIZATION_INFO_BIT_EXT |
         VK_PIPELINE_CREATE_2_LINK_TIME_OPTIMIZATION_BIT_EXT));
"""+anchor)
anchor='   ir3_nir_lower_io(nir);'
insert53('tu_shader.cc',anchor,anchor+'\n'+'''   if (nir->info.stage == MESA_SHADER_VERTEX && key->gow53_vertex_only &&
       !nir->xfb_info && !key->multiview_mask &&
       (nir->info.outputs_written & BITFIELD64_BIT(VARYING_SLOT_POS)) &&
       (nir->info.outputs_written >> VARYING_SLOT_VAR0)) {
      // A complete VS-only pipeline has no consumer for generic outputs.
      // Keep every position export and all memory side effects.
      nir_foreach_block(block, nir_shader_get_entrypoint(nir)) {
         nir_foreach_instr_safe(ins, block) {
            if (ins->type != nir_instr_type_intrinsic) continue;
            auto *i = nir_instr_as_intrinsic(ins);
            if (i->intrinsic == nir_intrinsic_store_output &&
                nir_intrinsic_io_semantics(i).location >= VARYING_SLOT_VAR0 &&
                nir_intrinsic_io_semantics(i).location <= VARYING_SLOT_VAR31 &&
                nir_src_is_const(i->src[1]) && !nir_src_as_uint(i->src[1]))
               nir_instr_remove(ins);
         }
      }
      nir_opt_dce(nir);
      nir_shader_gather_info(nir, nir_shader_get_entrypoint(nir));
      nir_recompute_io_bases(nir,nir_var_shader_out);
   }''')
ir=root.parent/'ir3'
copyfile(Path(__file__).with_name('gow53.h'),ir/'gow53.h')
def replace_ir(file,old,new):
    target=ir/file
    target.write_text(change(target.read_text(),old,new))
replace_ir('ir3_shader.h','   bool gow47_tex;', '   bool gow47_tex;\n   uint8_t gow53;')
replace_ir('ir3.h','int ir3_sched(struct ir3 *ir, unsigned cutout_samples);',
           'int ir3_sched(struct ir3 *ir, unsigned cutout_samples, unsigned schedule_id);')
replace_ir('ir3_compiler_nir.c','ir3_sched(ir, so->shader_options.cutout_samples);',
           'ir3_sched(ir, so->shader_options.cutout_samples, so->shader_options.gow53);')

for name in ('gow50.h','gow51.h','selector.h','quad50.h'):
    copyfile(Path(__file__).with_name(name),root/name)
p=root/'tu_shader.cc'
s='#include "gow49.h"\n'+p.read_text()
s=change(s,'#include "tu_shader.h"','#include "tu_shader.h"\n#include "quad50.h"\n#include "selector.h"\n#include "gow51.h"\n#define GOW53_NIR\n#include "../ir3/gow53.h"\n#undef GOW53_NIR')
s=change(s,'   unsigned shadow_samples = 0;', '''   unsigned shadow_samples = 0;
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
         static thread_local unsigned variants49;
         if (++variants49 <= 24)
            fprintf(stderr,"GOW49 compute fetch=%u lod=%u writes=%u span=%u moved=%d\\n",
                    fetch49,lod49,writes49,span49,int(changed49));
      }
   }
   const unsigned comparisons50 = gow50::prune(nir);
   const unsigned tables50 = gow50::selectors(nir);
   const unsigned lanes50 = gow50::quads(nir);
   const unsigned schedule53 = dev->physical_device->info->chip == A8XX ?
      gow53_select(nir) : 0;
   if (comparisons50 || tables50 || lanes50) {
      static thread_local unsigned changed50;
      if (++changed50<=64)
         fprintf(stderr,"GOW50 NIR comparisons=%u tables=%u quad=%u\\n",
                 comparisons50,tables50,lanes50);
   }''')
s=change(s,'      .shadow_samples = static_cast<uint8_t>(shadow_samples),',
         '      .shadow_samples = static_cast<uint8_t>(shadow_samples),\n      .gow53 = static_cast<uint8_t>(schedule53),')
p.write_text(s)

# Report the final FDL decision, including layouts demoted by hardware checks.
insert53('tu_image.cc','      if (TU_DEBUG(LAYOUT))\n         fdl_dump_layout(layout);',
r'''      if (pCreateInfo->extent.width == 1280 && pCreateInfo->extent.height == 720 &&
          (pCreateInfo->usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) &&
          (pCreateInfo->flags & VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT)) {
         static thread_local unsigned images54;
         if (++images54 <= 64 || (images54 & 255u) == 0) {
            const VkImageFormatListCreateInfo *list54 =
               vk_find_struct_const(pCreateInfo->pNext, IMAGE_FORMAT_LIST_CREATE_INFO);
            fprintf(stderr, "GOW54 UBWC image=%u fmt=%u views=%u enabled=%d usage=%x\n",
                    images54, unsigned(pCreateInfo->format), list54 ? list54->viewFormatCount : 0,
                    int(fdl_ubwc_enabled(layout, 0)), unsigned(pCreateInfo->usage));
         }
      }
      if (TU_DEBUG(LAYOUT))
         fdl_dump_layout(layout);''')

# Gen8 counter selection goes through KGSL. No performance registers are written.
copyfile(Path(__file__).with_name('gow55_kgsl.h'),root/'gow55_kgsl.h')
p=root/'tu_knl_kgsl.cc'
s=p.read_text()
anchor='static int\nkgsl_submitqueue_new('
s=change(s,anchor,'#include "gow55_kgsl.h"\nstatic Gow55Traffic traffic55;\n\n'+anchor)
anchor='   dev->fd = dev->physical_device->local_fd;'
s=change(s,anchor,anchor+'''
   const char *timing55=std::getenv("GOW3_GPU_PROFILE");
   if (dev->physical_device->info->chip == A8XX && timing55 && timing55[0]=='1' &&
       std::getenv("GOW2018_HDR_PIPELINE"))
      traffic55.begin(dev, dev->fd);''')
anchor='kgsl_device_finish(struct tu_device *dev)\n{'
s=change(s,anchor,anchor+'\n   traffic55.finish(dev);')
i=s.index('\n{',s.index('\nkgsl_queue_submit(struct tu_queue *queue,'))+2
s=s[:i]+'\n   traffic55.sample(queue->device);'+s[i:]
p.write_text(s)

copyfile(Path(__file__).with_name('gow55.h'),root/'gow55.h')
copyfile(Path(__file__).with_name('gow60.h'),root/'gow60.h')
copyfile(Path(__file__).with_name('gow61.h'),root/'gow61.h')
copyfile(Path(__file__).with_name('gow_lookup.h'),root/'gow_lookup.h')
copyfile(Path(__file__).with_name('gow62.h'),root/'gow62.h')
insert53('tu_shader.cc','#undef GOW53_NIR','#undef GOW53_NIR\n#include "gow55.h"\n#include "gow60.h"\n#include "gow61.h"\n#include "gow62.h"\n#include "gow_lookup.h"')
anchor='      gow53_select(nir) : 0;'
insert53('tu_shader.cc',anchor,anchor+'''
   unsigned exact60=0;
   if (dev->physical_device->info->chip == A8XX) {
      gow55_select(nir,lanes50);
      if (std::getenv("GOW2018_HDR_PIPELINE")) {
         const char *full60=std::getenv("GOW60_KEYS");
         unsigned mode59=gow59::select60(nir,full60 && full60[0]=='1');
         exact60=mode59;
         static thread_local unsigned total59, hit59;
         ++total59;hit59+=mode59!=0;
         if (mode59 || (total59%128==0))
            fprintf(stderr,"GOW59F compiler total=%u hit=%u stage=%u mode=%u\\n",
                    total59,hit59,unsigned(nir->info.stage),mode59);
      }
   }''')

p=root/'tu_shader.cc'
s=p.read_text()
i=s.index('tu_shader_create(struct tu_device *dev,')
anchor='   struct ir3_shader *ir3_shader =\n      ir3_shader_from_nir(dev->compiler, nir, &options);'
j=s.index(anchor,i)
s=s[:j]+"""   const bool profile61=dev->physical_device->info->chip == A8XX &&
      std::getenv("GOW2018_HDR_PIPELINE");
   const unsigned portable60=profile61 && !exact60 && !std::getenv("GOW60_DISABLE_PORTABLE") ? gow60::portable_mode(nir) : 0;
   gow61::Plan plan61;
   if(profile61 && !std::getenv("GOW61_DISABLE_SEARCH")) {
      plan61=gow61::prepare(nir,portable60);
   } else if(portable60 && !std::getenv("GOW60_DISABLE_PORTABLE")) {
      if(auto *n=gow60::make_candidate(nir,portable60))
         plan61.variants[plan61.count++]={n,portable60};
   }
   const bool ready60=portable60 && plan61.count && plan61.variants[0].mode==portable60;
   std::array<nir_shader*,2> lookup_candidates{};
   if(profile61 && !std::getenv("GOW61_DISABLE_SEARCH") && !std::getenv("GOW62_DISABLE_WORK") &&
      nir->info.stage==MESA_SHADER_COMPUTE && !nir->info.workgroup_size_variable &&
      nir->info.workgroup_size[0]==64 && nir->info.workgroup_size[1]==1 &&
      nir->info.workgroup_size[2]==1 && mux::eligible(nir)) {
      for(unsigned k=0;k<lookup_candidates.size();++k){
         auto *candidate=nir_shader_clone(ralloc_parent(nir),nir);
         if(mux::run(candidate,k==0?32u:8u))lookup_candidates[k]=candidate;
         else ralloc_free(candidate);
      }
   }
   std::array<nir_shader*,2> candidates62{};
   if(profile61 && !std::getenv("GOW61_DISABLE_SEARCH") && !std::getenv("GOW62_DISABLE_WORK"))
      for(unsigned k=0;k<candidates62.size();++k)
         candidates62[k]=gow62::prepare(nir,k);
"""+s[j:]
anchor='   shader->variant =\n      ir3_shader_create_variant(ir3_shader, ir3_key, executable_info);'
s=change(s,anchor,anchor+"""
   gow61::Result result61;
   shader->variant=gow61::choose(shader->variant,plan61,dev->compiler,&options,
                                 ir3_key,executable_info,result61);
   if(profile61) {
      static thread_local unsigned total61, hits61, probes61;
      ++total61;hits61+=result61.selected!=0;probes61+=result61.tried;
      if(result61.selected || total61%128==0)
         fprintf(stderr,"GOW61 compiler total=%u hits=%u probes=%u stage=%u mode=%u variants=%u cost=%llu->%llu\\n",
                 total61,hits61,probes61,unsigned(shader->variant->type),result61.selected,
                 result61.tried,(unsigned long long)result61.before,(unsigned long long)result61.after);
   }
   if (portable60) {
      static thread_local unsigned probes60, hits60;
      const bool selected60=ready60 && result61.selected==portable60;
      ++probes60;hits60+=selected60;
      fprintf(stderr,"GOW60 compiler mode=%u candidate=%u accepted=%u probes=%u hits=%u\\n",
              portable60,unsigned(ready60),unsigned(selected60),probes60,hits60);
   }
   if(profile61 && shader->variant) {
      unsigned before62=shader->variant->info.instrs_count;
      auto cost62=gow60::cost(shader->variant->info);
      unsigned tried62=0, selected62=0;
      for(unsigned k=0;k<candidates62.size();++k) {
         if(!candidates62[k])continue;
         ++tried62;
         bool hit=false;
         shader->variant=gow62::choose(shader->variant,candidates62[k],dev->compiler,&options,
                                      ir3_key,executable_info,hit);
         if(hit)selected62=k+1;
      }
      static thread_local unsigned total62, hits62, probes62;
      ++total62;hits62+=selected62!=0;probes62+=tried62;
      if(selected62 || total62%128==0)
         fprintf(stderr,"GOW62 compiler total=%u hits=%u probes=%u stage=%u mode=%u instructions=%u->%u cost=%llu->%llu\\n",
                 total62,hits62,probes62,unsigned(shader->variant->type),selected62,
                 before62,shader->variant->info.instrs_count,
                 (unsigned long long)cost62,(unsigned long long)gow60::cost(shader->variant->info));
   } else {
      for(auto *n:candidates62)if(n)ralloc_free(n);
   }
   for(auto *n:lookup_candidates) {
      if(!n)continue;
      bool accepted=false;
      shader->variant=gow62::choose(shader->variant,n,dev->compiler,&options,
                                   ir3_key,executable_info,accepted);
   }""")
p.write_text(s)

# IR3's shared disk cache otherwise aliases backend-only schedules with the
# original NIR. Key all custom backend choices before compiling any variant.
p=root.parent/'ir3'/'ir3_disk_cache.cpp'
s=p.read_text()
anchor='   /* Note that on some gens stream-out is lowered in ir3 to stg.'
s=change(s,anchor,'''
   _mesa_blake3_update(&ctx, &shader->options.gow53,
                     sizeof(shader->options.gow53));

'''+anchor)
p.write_text(s)
