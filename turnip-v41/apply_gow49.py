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
   std::atomic<unsigned> probe_divisor128{1};
   std::atomic<uint32_t> refcount = 0; /* Reference count to prevent deletion when active. */''')
s=change(s,'   bool can_early_return = !config.test(mod_flag::PREEMPT_OPTIMIZE);',
'''   bool can_early_return = !config.test(mod_flag::PREEMPT_OPTIMIZE);
   unsigned family49 = 0;
   if (pass->subpass_count == 1 && pass->subpasses[0].color_count == 5) {
      static thread_local unsigned seen49;
      const auto &sp49 = pass->subpasses[0];
      if (++seen49 <= 8 || (seen49 & 8191u) == 0)
         fprintf(stderr, "GOW49 MRT5 seen=%u draws=%u attachments=%u slots=%u unused=%d ds=%u feedback=%d extent=%ux%u\\n",
                 seen49,rp_state->drawcall_count,pass->attachment_count,sp49.resolve_count,
                 int(gow49::unused_slots(sp49.resolve_attachments,sp49.resolve_count)),
                 sp49.depth_stencil_attachment.attachment,int(sp49.feedback_loop_color || sp49.feedback_loop_ds),
                 unsigned(framebuffer->width),unsigned(framebuffer->height));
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
      if ((++batches49[family49] & 8191u) == 1) {
         if (family49==5)
            fprintf(stderr,"GOW128 MRT5 eligible surface=%ux%u draws=%u\\n",
                    unsigned(framebuffer->width),unsigned(framebuffer->height),rp_state->drawcall_count);
         fprintf(stderr,"GOW49 fix1 target=%u eligible=%u draws=%u hash=%llx\\n",
                 family49,batches49[family49],rp_state->drawcall_count,(unsigned long long)history.hash);
      }
   }''')
s=change(s,'         sysmem_probability.store(sysmem_prob, std::memory_order_relaxed);',
'''         unsigned family49 = history.gow49_family.load(std::memory_order_relaxed);
         unsigned divisor128 = 1;
         if (family49 && !locked && !immediate && sysmem_ema.count >= 8 && gmem_ema.count >= 8) {
            sysmem_prob = gow49::probability(sysmem_prob, sysmem_ema.get(), gmem_ema.get(),
                                             sysmem_ema.count, gmem_ema.count);
            sysmem_prob = gow49::mrt54(family49, sysmem_prob, sysmem_ema.get(),
                gmem_ema.get(), sysmem_ema.count, gmem_ema.count);
            divisor128 = gow49::probe_divisor128(family49,sysmem_prob,sysmem_ema.get(),
               gmem_ema.get(),sysmem_ema.count,gmem_ema.count);
            static thread_local unsigned reports49[6]{};
            unsigned seq49 = ++reports49[family49];
            if (seq49 <= 8 || (seq49 & 2047u) == 0)
               fprintf(stderr, "GOW49 timing target=%u hash=%llx sys_us=%llu gmem_us=%llu sys_pct=%u\\n",
                       family49,(unsigned long long)history.hash,
                       (unsigned long long)ticks_to_us(sysmem_ema.get()),
                       (unsigned long long)ticks_to_us(gmem_ema.get()),sysmem_prob);
         }
         history.probe_divisor128.store(divisor128, std::memory_order_relaxed);
         sysmem_probability.store(sysmem_prob, std::memory_order_relaxed);''')
s=change(s,'         bool select_sysmem = (draw % PROBABILITY_MAX) < l_sysmem_probability;',
'''         const auto roll59 = draw;
         bool select_sysmem = (roll59 % PROBABILITY_MAX) < l_sysmem_probability;
         bool omit128 = false;
         if (history.gow49_family.load(std::memory_order_relaxed)==5) {
            static thread_local unsigned passes59, eligible59, avoided59, tiles59;
            static thread_local unsigned strong128, saved128, timers128;
            const auto divisor128 = history.probe_divisor128.load(std::memory_order_relaxed);
            ++passes59;
            if (l_sysmem_probability==99 && divisor128>1) {
               ++eligible59;
               strong128 += divisor128 == 8;
               if (skip_timer) {
                  omit128 = gow49::omit_extra128(l_sysmem_probability,divisor128,
                                                 roll59,PROBABILITY_MAX);
                  timers128 += omit128;
               }
               if (!select_sysmem && gow49::skip_probe128(l_sysmem_probability,divisor128,
                                                           roll59,PROBABILITY_MAX)) {
                  saved128 += (roll59 / PROBABILITY_MAX) % 4 == 0;
                  ++avoided59;
                  select_sysmem=true;
               }
            }
            tiles59+=!select_sysmem;
            if (passes59==2048) {
               fprintf(stderr,"GOW59D_MRT5 passes=%u eligible=%u avoided=%u tiles=%u strong128=%u extra128=%u timers128=%u\\n",
                       passes59,eligible59,avoided59,tiles59,strong128,saved128,timers128);
               strong128=saved128=timers128=0;
               passes59=eligible59=avoided59=tiles59=0;
            }
         }''')
# Reuse the ER11 internal timer path only for eligible reduced MRT5 passes.
# Keep the original resolution checks for all other passes and applications.
s=change(s,'       ((framebuffer->width == 1280 && framebuffer->height == 720) ||',
        '''       ((framebuffer->width == 1280 && framebuffer->height == 720) ||
        (family49 == 5 && gow49::reduced131(framebuffer->width, framebuffer->height)) ||''')
s=change(s,'*skip_timer = er11_skip_internal_timer(l_sysmem_probability, draw);',
          '*skip_timer = omit128 || er11_skip_internal_timer(l_sysmem_probability, draw);')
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
       nir->info.outputs_written ==
          (BITFIELD64_BIT(VARYING_SLOT_POS) | BITFIELD64_BIT(VARYING_SLOT_VAR0))) {
      // A complete VS-only pipeline has no consumer for generic output zero.
      // Keep every position export and all memory side effects.
      nir_foreach_block(block, nir_shader_get_entrypoint(nir)) {
         nir_foreach_instr_safe(ins, block) {
            if (ins->type != nir_instr_type_intrinsic) continue;
            auto *i = nir_instr_as_intrinsic(ins);
            if (i->intrinsic == nir_intrinsic_store_output &&
                nir_intrinsic_io_semantics(i).location == VARYING_SLOT_VAR0 &&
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

for name in ('gow66.h','gow66_table.h','gow66_range.h','imply66.h','end66.h','gow65_vote.h','interval65.h','rel65.h','cross65.h','share65.h','rank65.h','discard65.h','vec65.h','quad65.h','gow50.h','gow51.h','selector.h','quad50.h'):
    copyfile(Path(__file__).with_name(name),root/name)
p=root/'tu_shader.cc'
s='#include "gow49.h"\n'+p.read_text()
s=change(s,'#include "tu_shader.h"','#include "tu_shader.h"\n#include "quad50.h"\n#include "quad65.h"\n#include "discard65.h"\n#include "rank65.h"\n#include "share65.h"\n#include "cross65.h"\n#include "rel65.h"\n#include "interval65.h"\n#include "vec65.h"\n#include "selector.h"\n#include "gow51.h"\n#define GOW53_NIR\n#include "../ir3/gow53.h"\n#undef GOW53_NIR')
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
r'''      if (((pCreateInfo->extent.width == 1280 && pCreateInfo->extent.height == 720) ||
           (pCreateInfo->extent.width == 960 && pCreateInfo->extent.height == 540)) &&
          (pCreateInfo->usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) &&
          (pCreateInfo->flags & VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT)) {
         static thread_local unsigned counts128[2];
         auto &images54 = counts128[pCreateInfo->extent.width == 960];
         if (++images54 <= 64 || (images54 & 255u) == 0) {
            const VkImageFormatListCreateInfo *list54 =
               vk_find_struct_const(pCreateInfo->pNext, IMAGE_FORMAT_LIST_CREATE_INFO);
            fprintf(stderr, "GOW54 UBWC image=%u fmt=%u views=%u enabled=%d usage=%x extent=%ux%u\n",
                    images54, unsigned(pCreateInfo->format), list54 ? list54->viewFormatCount : 0,
                    int(fdl_ubwc_enabled(layout, 0)), unsigned(pCreateInfo->usage),
                    unsigned(pCreateInfo->extent.width), unsigned(pCreateInfo->extent.height));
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
copyfile(Path(__file__).with_name('gow62.h'),root/'gow62.h')
insert53('tu_shader.cc','#undef GOW53_NIR','#undef GOW53_NIR\n#include "gow55.h"\n#include "gow60.h"\n#include "gow61.h"\n#include "gow62.h"\n#include "gow65_vote.h"\n#include "gow66.h"')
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
   gow66::Plan plan66,second66,plan67,plan68,mask69,squarePlan69,extra70,madPlan70,plan71,fs71,plan73,plan75,plan76,plan77;
   if(profile61 && !std::getenv("GOW61_DISABLE_SEARCH") && !std::getenv("GOW62_DISABLE_WORK"))
   {
      plan66=gow66::prepare(nir);
      second66=gow66::prepare(nir,true);
      plan67=gow67::select(nir);
      plan68=gow68::prepare(nir);
      mask69=bits69::prepare(nir,plan66);
      squarePlan69=square69::prepare(nir,plan66);
      fs71=sample71::prepare(nir);
      plan71=gow71::prepare(nir,plan66,second66,key->gow53_vertex_only);
      madPlan70=mad70::prepare(nir,plan66,second66);
      extra70=tune70::prepare(nir,plan66,second66);
      plan73=gow73::prepare(nir);
      if(!executable_info)plan75=route75::plan(nir);
      if(!executable_info)plan76=work76::plan(nir,plan71,plan66,key->gow53_vertex_only);
      if(!executable_info)plan77=pipe77::plan(nir,plan76.n?plan76:plan75.n?plan75:plan71.n?plan71:plan66.n?plan66:plan73);
   }
   gow61::Plan plan61;
   if(profile61 && !std::getenv("GOW61_DISABLE_SEARCH")) {
      plan61=gow61::prepare(nir,portable60);
      if(plan73.n && !executable_info)trim74::limit(nir,options.gow53,plan61);
      if(plan75.n)route75::limit(nir,options.gow53,plan61);
      if(plan76.n)work76::limit(nir,options.gow53,plan61);
      if(plan77.n)pipe77::limit(nir,options.gow53,plan61);
   } else if(portable60 && !std::getenv("GOW60_DISABLE_PORTABLE")) {
      if(auto *n=gow60::make_candidate(nir,portable60))
         plan61.variants[plan61.count++]={n,portable60};
   }
   const bool ready60=portable60 && plan61.count && plan61.variants[0].mode==portable60;
   nir_shader *vote65=nullptr;
   nir_shader *range65=nullptr;
   nir_shader *vacant65=nullptr;
   nir_shader *candidate65=nullptr;
   if(profile61 && nir->info.stage==MESA_SHADER_FRAGMENT &&
      !std::getenv("GOW61_DISABLE_SEARCH") && !std::getenv("GOW62_DISABLE_WORK") &&
      !nir->info.fs.uses_fbfetch_output && !nir->info.fs.color_is_dual_source &&
      !nir->info.fs.pixel_interlock_ordered && !nir->info.fs.pixel_interlock_unordered &&
      !nir->info.fs.sample_interlock_ordered && !nir->info.fs.sample_interlock_unordered &&
      (nir->info.uses_wide_subgroup_intrinsics || nir->info.fs.uses_discard)) {
      auto *n=nir_shader_clone(ralloc_parent(nir),nir);
      bool changed65=gow65q::run(n);
      changed65|=discard65::run(n);
      auto *nrange=changed65?nir_shader_clone(ralloc_parent(n),n):n;
      if(interval65::run(nrange))range65=nrange;
      else ralloc_free(nrange);
      if(changed65)candidate65=n;
   }
   if(profile61 && nir->info.stage==MESA_SHADER_VERTEX &&
      key->gow53_vertex_only && !nir->xfb_info && !nir->info.writes_memory &&
      !std::getenv("GOW61_DISABLE_SEARCH") && !std::getenv("GOW62_DISABLE_WORK")) {
      auto *n=nir_shader_clone(ralloc_parent(nir),nir);
      if(vec65::run(n,dev->compiler))candidate65=n;
      else ralloc_free(n);
   }
   if(profile61 && nir->info.stage==MESA_SHADER_COMPUTE &&
      !std::getenv("GOW61_DISABLE_SEARCH") && !std::getenv("GOW62_DISABLE_WORK")) {
      auto *n=nir_shader_clone(ralloc_parent(nir),nir);
      vote65=gow65_vote::make(nir,dev->compiler,options);
      const bool rank65=lane65::run(n);
      if(rank65 && n->info.shared_size)nir_opt_algebraic(n);
      const bool private65=share65::run(n);
      const bool peer65=!private65 && cross65::run(n,options,dev->compiler);
      if(private65 || peer65){
         vacant65=nir_shader_clone(ralloc_parent(n),n);
         share65::vacant(vacant65);
      }
      const bool changed65=rank65 || private65 || peer65;
      auto *nrange=changed65?nir_shader_clone(ralloc_parent(n),n):n;
      bool matched65=rel65::run(nrange);
      matched65|=interval65::run(nrange);
      if(matched65)range65=nrange;
      else ralloc_free(nrange);
      if(changed65)candidate65=n;
   }
   auto repair69=wait69::prepare(nir,candidate65);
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
   for(auto *trial65 : {candidate65,vacant65,range65,vote65})if(trial65) {
      bool selected=false;
      shader->variant=gow62::choose(shader->variant,trial65,dev->compiler,&options,
                                    ir3_key,executable_info,selected);
   }
   shader->variant=gow66::choose(shader->variant,plan66,dev->compiler,&options,
                                 ir3_key,executable_info);
   shader->variant=gow66::choose(shader->variant,second66,dev->compiler,&options,
                                 ir3_key,executable_info);
   shader->variant=gow66::choose(shader->variant,extra70,dev->compiler,&options,ir3_key,executable_info);
   shader->variant=gow67::choose(shader->variant,plan67,dev->compiler,&options,
                                 ir3_key,executable_info);
   shader->variant=gow68::choose(shader->variant,plan68,dev->compiler,&options,
                                 ir3_key,executable_info);
   shader->variant=bits69::choose(shader->variant,mask69,dev->compiler,&options,
                                 ir3_key,executable_info);
   shader->variant=gow67::choose(shader->variant,squarePlan69,dev->compiler,&options,
                                 ir3_key,executable_info);
   shader->variant=wait69::choose(shader->variant,repair69,dev->compiler,&options,
                                 ir3_key,executable_info);
   shader->variant=mad70::choose(shader->variant,madPlan70,dev->compiler,&options,
                                 ir3_key,executable_info);
   shader->variant=gow71::choose(shader->variant,plan71,dev->compiler,&options,
                                 ir3_key,executable_info);
   shader->variant=sample71::choose(shader->variant,fs71,dev->compiler,&options,
                                    ir3_key,executable_info);
   shader->variant=gow73::choose(shader->variant,plan73,dev->compiler,&options,ir3_key,executable_info);
   shader->variant=route75::choose(shader->variant,plan75,dev->compiler,&options,ir3_key,executable_info);
   shader->variant=work76::choose(shader->variant,plan76,dev->compiler,&options,ir3_key,executable_info);
   shader->variant=pipe77::choose(shader->variant,plan77,dev->compiler,&options,ir3_key,executable_info);""")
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


from pathlib import Path
import shutil
root=Path('src/freedreno/vulkan')
shutil.copy(Path(__file__).with_name('gow_timing.h'),root/'gow_timing.h')
p=root/'tu_autotune.cc'
s=p.read_text()
def update(a,b):
 global s
 assert s.count(a)==1
 s=s.replace(a,b)
update('   uint64_t get_rp_duration()', '   bool get_rp_duration(uint64_t &duration)')
update('      return (gpu.ts_end - gpu.ts_start) + (gpu.ts_binning_end - gpu.ts_binning_start);','''      return gow_timing::duration(gpu.ts_start,gpu.ts_end,gpu.ts_binning_start,
                                  gpu.ts_binning_end,duration);''')
update('''         if (entry.sysmem) {
            uint64_t rp_duration = entry.get_rp_duration();

            sysmem_rp_average.add(rp_duration);''','''         uint64_t rp_duration;
         if (!entry.get_rp_duration(rp_duration)) {
            return;
         }
         if (entry.sysmem) {
            sysmem_rp_average.add(rp_duration);''')
update('gmem_rp_average.add(entry.get_rp_duration());','gmem_rp_average.add(rp_duration);')
update('         max_duration = MAX2(max_duration, tile.ts_end - tile.ts_start);','''         if (tile.ts_start && tile.ts_end >= tile.ts_start)
            max_duration = MAX2(max_duration, tile.ts_end - tile.ts_start);''')
p.write_text('#include "gow_timing.h"\n'+s)

from pathlib import Path
def edit(src):
 p=src.index('\ncopy_buffer(struct tu_cmd_buffer *cmd,')
 i=src.index('   while (blocks) {',p)
 j=src.index('      uint32_t src_x',i)
 assert src[i:j]=='   while (blocks) {\n'
 assert 'ops->setup' in src[p:i]
 return src[:i]+'''   const bool lines65 = CHIP == A8XX && !((src_va | dst_va) & 63u);
   while (blocks) {
      // Stream complete cache lines as linear rows on A8xx. The original
      // format, common block size, unaligned-store tracking, and the
      // single-row tail remain intact. Never round either surface up.
      if (lines65 && blocks > 0x4000u) {
         const uint64_t bytes65 = blocks * block_size;
         uint32_t pitch65 = 16384u;
         if (bytes65 <= 8192ull * 4096u && !(bytes65 & 8191u) && (bytes65 & 16383u))
            pitch65 = 8192u;
         else if (bytes65 <= 4096ull * 4096u && !(bytes65 & 4095u) && (bytes65 & 8191u))
            pitch65 = 4096u;
         const uint32_t row65 = pitch65 / block_size;
         const uint32_t rows65 = MIN2(blocks / row65, 4096u);
         const uint64_t span65 = uint64_t(row65) * rows65;
         // For exactly two original blits, require a single replacement.
         if (rows65 > 1 && (span65 == blocks || blocks > 0x8000u)) {
            ops->src_buffer(cmd, cs, format, src_va, pitch65, row65, rows65, format);
            ops->dst_buffer(cs, format, dst_va, pitch65, format);
            ops->coords(cmd, cs, (VkOffset2D) {0, 0}, (VkOffset2D) {0, 0},
                        (VkExtent2D) {row65, rows65});
            ops->run(cmd, cs);
            src_va += span65 * block_size;
            dst_va += span65 * block_size;
            blocks -= span65;
            continue;
         }
      }
'''+src[j:]

blit65 = root / 'tu_clear_blit.cc'
blit65.write_text(edit(blit65.read_text()))

replace_ir("ir3_postsched.c",'   /* Try to schedule inputs with a higher priority',"""   /* Prefer work which releases multiple ready consumers. Account for
    * remaining scoreboard latency separately from mandatory delay slots. */
   unsigned schedule70=ctx->v->shader_options.gow53;
   if(schedule70>=128 && schedule70<192) schedule70=80+2*((schedule70-128)>>4);
   if(schedule70>=80 && schedule70<96){
      unsigned m=schedule70-80;
      int64_t best=INT64_MIN;
      foreach_sched_node(n,&ctx->dag->heads){
         int ready=0,blocked=0;
         util_dynarray_foreach (&n->dag.edges, struct dag_edge, edge) {
            struct ir3_postsched_node *child=(struct ir3_postsched_node*)edge->child;
            if(child->dag.parent_count==1) ready++;
            else if(child->dag.parent_count==2) blocked++;
         }
         int64_t score=(int64_t)n->max_delay+((m&1)?-5:9)*(ready*3+blocked);
         score-=(int64_t)node_delay(ctx,n)*((m&2)?512:8);
         score-=(int64_t)node_delay_soft(ctx,n)*((m&4)?96:3);
         if(is_sy_producer(n->instr))score+=(m&8)?-64:64;
         if(is_ss_producer(n->instr))score+=(m&8)?-8:8;
         if(!chosen||score>best){best=score;chosen=n;}
      }
      if(chosen)return chosen->instr;
   }
   /* Try to schedule inputs with a higher priority""")

replace_ir("ir3_sched.c",'   const struct gow53_policy *policy;',"""   unsigned batch71;
   const struct gow53_policy *policy;""")
replace_ir("ir3_sched.c",'   const unsigned issue=ctx->policy->issue;',"""   /* Keep the next independent address chain ready while a small batch
    * of reads is outstanding. Prefer freeing values once the batch fills. */
   if(ctx->batch71){
      unsigned mode=ctx->batch71-1;
      unsigned pending=ctx->sy_index-ctx->first_outstanding_sy_index;
      bool full=pending>=2+(mode&3);
      int64_t best=INT64_MIN;
      foreach_sched_node(n,&ctx->dag->heads){
         if(!check_instr(ctx,notes,n->instr)||n->output)continue;
         bool fetch=is_sy_producer(n->instr);
         if(fetch&&full)continue;
         bool waits=sched_check_src_cond(n->instr,is_outstanding_sy,ctx);
         if(should_defer(ctx,n->instr))continue;
         int live=live_effect(n->instr);
         int64_t score=n->max_delay;
         score-=(int64_t)live*((mode&4)?24:8);
         score-=(int64_t)node_delay(ctx,n)*6;
         if(fetch)score+=pending?256:64;
         if(waits)score-=full?0:768;
         if(full&&live<0)score+=256;
         util_dynarray_foreach (&n->dag.edges,struct dag_edge,e){
            struct ir3_sched_node *child=(struct ir3_sched_node*)e->child;
            if(child->dag.parent_count!=1)continue;
            if(is_sy_producer(child->instr))score+=full?8:192;
            else if(!is_meta(child->instr))score+=(mode&8)?16:1;
         }
         if(!chosen||score>best){best=score;chosen=n;}
      }
      if(chosen)return chosen->instr;
   }
   const unsigned issue=ctx->policy->issue;""")
replace_ir("ir3_sched.c",'   ctx->policy = gow53_policy_for(schedule_id);',"""   ctx->batch71 = schedule_id>=128 && schedule_id<192 ? ((schedule_id-128)&15)+1 : schedule_id>=112 && schedule_id<128 ? schedule_id-111 : 0;
   ctx->policy = gow53_policy_for(schedule_id);""")

# GOW74. Pipeline policy participates in tu_hash_stage; zero is the fallback.
insert53('tu_shader.h','   bool gow53_vertex_only;','''   bool gow53_vertex_only;
   uint8_t params74;''')
insert53('tu_shader.h','   uint8_t active_desc_sets;','''   uint8_t active_desc_sets;
   bool fixed74;''')
insert53('tu_pipeline.cc','#include "tu_pipeline.h"','#include "tu_pipeline.h"\n#include <cstdlib>')
anchor74='   tu_hash_compute(pipeline_blake3, flags, stage_info, layout, &key);'
insert53('tu_pipeline.cc',anchor74,'''   if (dev->physical_device->info->chip == A8XX &&
       std::getenv("GOW2018_HDR_PIPELINE") && !std::getenv("GOW74_DISABLE")) {
      key.params74 = (flags & VK_PIPELINE_CREATE_DISPATCH_BASE_BIT) ? 1 : 2;
   }
'''+anchor74)
insert53('tu_shader.cc','   io.boolean(shader->per_layer_viewport);','''   // Preserve original one-byte cache layout. Old values cannot enable this.
   uint8_t state74 = 0;
   if constexpr (IO::is_write())
      state74 = (shader->per_layer_viewport ? 1u : 0u) | (shader->fixed74 ? 4u : 0u);
   io.u8(state74);
   if constexpr (!IO::is_write()) {
      shader->per_layer_viewport = state74 & 1u;
      shader->fixed74 = state74 == 4 || state74 == 5;
   }''')
anchor74='   const unsigned portable60='
insert53('tu_shader.cc',anchor74,'''   shader->fixed74 = profile61 && key->params74 && grid74::independent(nir,ir3_key);
   if (shader->fixed74 && key->params74 == 2 && !executable_info)
      grid74::fold_selected(nir);
'''+anchor74)
p=root/'tu_cmd_buffer.cc'
s=p.read_text()
start=s.index('tu_emit_compute_driver_params(struct tu_cmd_buffer *cmd,')
i=s.index('      if (!info->indirect) {',start)
assert 'driver_params_ubo.size' in s[start:i] and 'direct_indirect_load' in s[start:i]
j=s.index('         auto &last = cmd->state.er11_last;',i)
assert 'build_driver_params_cs(variant, info)' in s[i:j]
s=s[:i]+'''      // The original grid is still consumed by CP_EXEC_CS_INDIRECT.
      // Only the unobserved prefix in the constant block is canonicalized.
      const bool fixed74 = CHIP == A8XX && shader->fixed74 &&
         !info->unaligned && (num_consts == 7 || num_consts == 8) &&
         !(info->offsets[0] | info->offsets[1] | info->offsets[2]);
      if (!info->indirect || fixed74) {'''+s[i+len('      if (!info->indirect) {'):j]+'''         if (fixed74) {
            driver_params.num_work_groups_x = 0;
            driver_params.num_work_groups_y = 0;
            driver_params.num_work_groups_z = 0;
            num_consts = 8; // same two vec4 slots, initialized subgroup size
         }
'''+s[j:]
p.write_text(s)

# Adapted from ideas in DeathKhan/mesa-turnip-a830 fix20 and fix23.
replace_ir("ir3_sched.c","   unsigned batch71;", """   unsigned latency75;
   unsigned batch71;""")
replace_ir("ir3_sched.c","   ctx->policy = gow53_policy_for(schedule_id);", """   ctx->latency75 = (schedule_id >= 192 && schedule_id < 208) ? schedule_id-192 : 0;
   ctx->policy = gow53_policy_for(schedule_id);""")
replace_ir("ir3_sched.c","      enum choose_instr_dec_rank rank;\n      if (live < 0) {", """      enum choose_instr_dec_rank rank;
      if (ctx->latency75 & 2) {
         rank = d ? (live < 0 ? DEC_NEUTRAL_READY : DEC_NEUTRAL)
                  : (live < 0 ? DEC_FREED_READY : DEC_FREED);
      } else if (live < 0) {""")
replace_ir("ir3_sched.c","   chosen = choose_instr_dec(ctx, notes, true);","""   if ((ctx->latency75 & 12) && !ctx->block->in_early_preamble &&
       ctx->sy_index-ctx->first_outstanding_sy_index < 2*(int)(ctx->latency75 >> 2)) {
      struct ir3_sched_node *load75 = NULL;
      foreach_sched_node(n, &ctx->dag->heads) {
         if (!is_sy_producer(n->instr) || n->output ||
             writes_addr0(n->instr) || writes_addr1(n->instr) ||
             should_defer(ctx,n->instr) || !check_instr(ctx,notes,n->instr) ||
             node_delay(ctx,n)) continue;
         if (!load75 || n->max_delay > load75->max_delay) load75=n;
      }
      if (load75) return load75->instr;
   }
   chosen = choose_instr_dec(ctx, notes, true);""")
for unit75 in ('ss','sy'):
    line75='      bd->'+unit75+'_delay--;'
    replace_ir("ir3_postsched.c",line75, """      const unsigned id75 = ctx->v->shader_options.gow53;
      unsigned step75 = 1;
      if (id75 >= 192 && id75 < 208 && (id75 & 1)) step75 += n->delay;
      bd->%s_delay -= MIN2(bd->%s_delay,step75);"""%(unit75,unit75))
replace_ir("ir3_postsched.c","      if (d > soft52)","""      unsigned id75 = ctx->v->shader_options.gow53;
      if (d > soft52 && !(id75 >= 192 && id75 < 208 && (id75 & 1)))""")

# Lab78. Keep the mode private to this IR and include it in the disk key.
replace_ir('ir3_shader.h','   uint8_t gow53;', '   uint8_t gow53;\n   uint32_t gow78;\n   uint32_t gow79;')
replace_ir('ir3.h','struct ir3 {\n   struct ir3_compiler *compiler;', 'struct ir3 {\n   struct ir3_compiler *compiler;\n   uint32_t gow78;')
replace_ir('ir3.c','   shader->type = v->type;', '   shader->type = v->type;\n   shader->gow78 = v->binning_pass ? 0 : v->shader_options.gow78;')
replace_ir('ir3_disk_cache.cpp','                     sizeof(shader->options.gow53));',
           """                     sizeof(shader->options.gow53));
   _mesa_blake3_update(&ctx, &shader->options.gow78, sizeof(shader->options.gow78));
   _mesa_blake3_update(&ctx, &shader->options.gow79, sizeof(shader->options.gow79));""")
for name in ('gow78.h','end78.h','gow83.h'):
    copyfile(Path(__file__).with_name(name),root/name)
for name in ('gow60.h','gow62.h','gow66.h'):
    header=root/name
    a=header.read_text()
    assert 'ir3_shader_create_variant(' in a
    header.write_text(a.replace('ir3_shader_create_variant(','gow78::capture('))
p=root/'tu_shader.cc'
s=change(p.read_text(),'#include "gow60.h"','#include "gow78.h"\n#include "gow60.h"')
s=change(s,'#include "gow66.h"','#include "gow66.h"\n#include "gow83.h"\n#include "end78.h"')
anchor='   struct ir3_shader *ir3_shader =\n      ir3_shader_from_nir(dev->compiler, nir, &options);'
s=change(s,anchor, """   gow78::Scope scope78(nir,profile61 && !executable_info &&
      !std::getenv("GOW61_DISABLE_SEARCH") && !std::getenv("GOW62_DISABLE_WORK"));
"""+anchor)
s=change(s,'ir3_shader_create_variant(ir3_shader, ir3_key, executable_info);',
           'gow78::capture(ir3_shader, ir3_key, executable_info);')
anchor='   shader->variant=pipe77::choose(shader->variant,plan77,dev->compiler,&options,ir3_key,executable_info);'
s=change(s,anchor,anchor+"""
   shader->variant=gow78::finish(scope78,shader->variant,dev->compiler,ir3_key);""")
p.write_text(s)
copyfile(Path(__file__).with_name('late79.h'),ir/'late79.h')
anchor79='void\nir3_nir_lower_variant(struct ir3_shader_variant *so,'
replace_ir('ir3_nir.c',anchor79,'#include "late79.h"\nextern void tu_gow83_lower(nir_shader *, unsigned) __attribute__((weak));\n\n'+anchor79)
anchor79='   nir_sweep(s);\n}\n\nbool\nir3_get_driver_param_info('
replace_ir('ir3_nir.c',anchor79,'   nir_sweep(s);\n   if (!so->binning_pass && so->shader_options.gow79)\n      {\n         unsigned mode = so->shader_options.gow79;\n         if (mode & 65535u) gow79_late(s, mode & 65535u);\n         if ((mode >> 16) && tu_gow83_lower) tu_gow83_lower(s, mode >> 16);\n      }\n}\n\nbool\nir3_get_driver_param_info(')
# Local scheduling edits
replace_ir("ir3_sched.c",r"""   bool two_samples;
   unsigned latency75;
   unsigned batch71;
   const struct gow53_policy *policy;
   struct ir3_block *block; /* the current block */
   struct dag *dag;
""",r"""   bool two_samples;
   unsigned latency75;
   unsigned batch71;
   bool main78;
   int load78;
   const struct gow53_policy *policy;
   struct ir3_block *block; /* the current block */
   struct dag *dag;
""")
replace_ir("ir3_sched.c",r"""   struct ir3_instruction *instr;

   unsigned delay;
   unsigned max_delay;

   unsigned sy_index;
   unsigned ss_index;
""",r"""   struct ir3_instruction *instr;

   unsigned delay;
   unsigned max_delay, next_fetch79;

   unsigned sy_index;
   unsigned ss_index;
""")
replace_ir("ir3_sched.c",r"""   return new_addr;
}

static void
schedule(struct ir3_sched_ctx *ctx, struct ir3_instruction *instr)
{
   assert(ctx->block == instr->block);

   /* remove from depth list:
    */
   list_delinit(&instr->node);
""",r"""   return new_addr;
}

static int live_effect(struct ir3_instruction *instr);
static void
schedule(struct ir3_sched_ctx *ctx, struct ir3_instruction *instr)
{
   assert(ctx->block == instr->block);

   if(ctx->main78 && ((ctx->ir->gow78&8191)>>7))ctx->load78+=live_effect(instr);
   /* remove from depth list:
    */
   list_delinit(&instr->node);
""")
replace_ir("ir3_sched.c",r"""    * liveness rules. Upper fields weight live values, delays and loads. */
   /* Keep the next independent address chain ready while a small batch
    * of reads is outstanding. Prefer freeing values once the batch fills. */
   if(ctx->batch71){
      unsigned mode=ctx->batch71-1;
      unsigned pending=ctx->sy_index-ctx->first_outstanding_sy_index;
""",r"""    * liveness rules. Upper fields weight live values, delays and loads. */
   /* Keep the next independent address chain ready while a small batch
    * of reads is outstanding. Prefer freeing values once the batch fills. */
   /* Before RA, constrain live values while issuing independent reads.
    * Bits 1..6 select priority, 7..12 the target live scalar count in
    * pairs, 19..21 the issue phase. A zero mode preserves the old path. */
   const unsigned search78=ctx->ir->gow78;
   unsigned phase78=(search78>>19)&7;
   unsigned m79=search78>>22;
   bool pick78=!phase78 ||
         (phase78==1 && ctx->remaining_tex) ||
         (phase78==2 && !ctx->remaining_tex) ||
         (phase78==3 && ctx->sy_index==0) ||
         (phase78==4 && ctx->sy_index>0) ||
         (phase78==5 && ctx->remaining_tex>2) ||
         (phase78==6 && ctx->sy_delay) ||
         (phase78==7 && !ctx->sy_delay);
   if(ctx->main78 && pick78 && ((search78&8191)>>1)) {
      unsigned policy=(search78&8191)>>1;
      unsigned pending=ctx->sy_index-ctx->first_outstanding_sy_index;
      int64_t best=INT64_MIN;
      foreach_sched_node(n,&ctx->dag->heads) {
         struct ir3_instruction *i=n->instr;
         if(n->output||!check_instr(ctx,notes,i))continue;
         if(writes_addr0(i)&&ctx->addr0)continue;
         if(writes_addr1(i)&&ctx->addr1)continue;
         int live=live_effect(i);
         int wait=sched_check_src_cond(i,is_outstanding_sy,ctx)?ctx->sy_delay:0;
         int ss=sched_check_src_cond(i,is_outstanding_ss,ctx)?ctx->ss_delay:0;
         int fetch=is_sy_producer(i);
         unsigned target=(policy&3)*3+3;
         int ready=0;
         util_dynarray_foreach(&n->dag.edges, struct dag_edge, edge) {
            struct ir3_sched_node *child=(struct ir3_sched_node*)edge->child;
            if(child->dag.parent_count==1)ready+=is_sy_producer(child->instr)?16:1;
         }
         int64_t score=(int)n->max_delay - live*((policy&4)?48:8) + ready*((policy&8)?8:0);
         score-=(int)node_delay(ctx,n)*((policy&16)?32:4);
         if(pending>=target)score+=fetch?-1500:(live<0?250:0);
         else if(fetch)score+=pending?700:((policy&32)?0:140);
         score-=ss*12;
         if(wait)score-=pending>=target?wait:wait*32;
         if(m79){
            if((m79&1)&&n->next_fetch79&&n->next_fetch79<=6&&pending<target)
               score+=64*(7-(int)n->next_fetch79);
            if(m79&2)score-=MAX2(ss,wait)*80;
            if(m79&4)score-=live*80;
            if(m79&8)score-=(int)node_delay(ctx,n)*100;
            if((m79&16)&&is_ss_producer(i))score+=ctx->ss_delay?240:100;
            if((m79&32)&&fetch)score-=pending?480:160;
            if((m79&64)&&pending>0&&!wait&&live<=0)score+=336;
            if((m79&128)&&is_meta(i))score-=100;
            if((m79&256)&&fetch)score+=384;
            if((m79&512)&&live>0&&!fetch)score-=500;
         }
         if((search78&8191)>>7) {
            int cap=2*(int)((search78&8191)>>7);
            int delta=MAX2(0,ctx->load78+live-cap)-MAX2(0,ctx->load78-cap);
            score-=delta*1600;
         }
         if(!chosen||score>best){chosen=n;best=score;}
      }
      if(chosen)return chosen->instr;
   }
   if(ctx->batch71){
      unsigned mode=ctx->batch71-1;
      unsigned pending=ctx->sy_index-ctx->first_outstanding_sy_index;
""")
replace_ir("ir3_sched.c",r"""   util_dynarray_foreach (&n->dag.edges, struct dag_edge, edge) {
      struct ir3_sched_node *child = (struct ir3_sched_node *)edge->child;
      max_delay = MAX2(child->max_delay, max_delay);
   }

   n->max_delay = MAX2(n->max_delay, max_delay + n->delay);
""",r"""   util_dynarray_foreach (&n->dag.edges, struct dag_edge, edge) {
      struct ir3_sched_node *child = (struct ir3_sched_node *)edge->child;
      max_delay = MAX2(child->max_delay, max_delay);
      const unsigned k=is_sy_producer(child->instr)?1:child->next_fetch79+1;
      if((k==1?is_sy_producer(child->instr):true)&&(!n->next_fetch79||n->next_fetch79>k))
         n->next_fetch79=k;
   }

   n->max_delay = MAX2(n->max_delay, max_delay + n->delay);
""")
replace_ir("ir3_sched.c",r"""sched_block(struct ir3_sched_ctx *ctx, struct ir3_block *block)
{
   ctx->block = block;

   /* addr writes are per-block: */
   ctx->addr0 = NULL;
""",r"""sched_block(struct ir3_sched_ctx *ctx, struct ir3_block *block)
{
   ctx->block = block;
   ctx->load78=0;
   if(ctx->ir->gow78 && block==ir3_after_preamble(ctx->ir))ctx->main78=true;

   /* addr writes are per-block: */
   ctx->addr0 = NULL;
""")
replace_ir("ir3_sched.c",r"""}

static void
add_barrier_deps(struct ir3_block *block, struct ir3_instruction *instr)
{
   struct list_head *prev = instr->node.prev;
   struct list_head *next = instr->node.next;

   /* add dependencies on previous instructions that must be scheduled
    * prior to the current instruction
    */
""",r"""}

static void
add_barrier_deps(struct ir3_block *block, struct ir3_instruction *instr, unsigned search78)
{
   struct list_head *prev = instr->node.prev;
   struct list_head *next = instr->node.next;

   /* Independent ISAM buffer reads need no ordering edge between
    * them. Scan through the entire class on both sides: the usual
    * transitive chain is no longer guaranteed. Retain all conflicts,
    * explicit dependencies, RAW, WAR and WAW. */
   /* add dependencies on previous instructions that must be scheduled
    * prior to the current instruction
    */
""")
replace_ir("ir3_sched.c",r"""         continue;

      if (instr->barrier_class == pi->barrier_class) {
         ir3_instr_add_dep(instr, pi);
         break;
      }

""",r"""         continue;

      if (instr->barrier_class == pi->barrier_class) {
         if((search78&1) && instr->barrier_class==IR3_BARRIER_BUFFER_R &&
             instr->opc==OPC_ISAM && pi->opc==OPC_ISAM && !depends_on(instr,pi))continue;
         ir3_instr_add_dep(instr, pi);
         if((search78&1) && instr->barrier_class==IR3_BARRIER_BUFFER_R)continue;
         break;
      }

""")
replace_ir("ir3_sched.c",r"""         continue;

      if (instr->barrier_class == ni->barrier_class) {
         ir3_instr_add_dep(ni, instr);
         break;
      }

""",r"""         continue;

      if (instr->barrier_class == ni->barrier_class) {
         if((search78&1) && instr->barrier_class==IR3_BARRIER_BUFFER_R &&
             ni->opc==OPC_ISAM && instr->opc==OPC_ISAM && !depends_on(ni,instr))continue;
         ir3_instr_add_dep(ni, instr);
         if((search78&1) && instr->barrier_class==IR3_BARRIER_BUFFER_R)continue;
         break;
      }

""")
replace_ir("ir3_sched.c",r"""bool
ir3_sched_add_deps(struct ir3 *ir)
{
   bool progress = false;

   foreach_block (block, &ir->block_list) {
      foreach_instr (instr, &block->instr_list) {
         if (instr->barrier_class) {
            add_barrier_deps(block, instr);
            progress = true;
         }

""",r"""bool
ir3_sched_add_deps(struct ir3 *ir)
{
   bool main78=false;
   bool progress = false;

   foreach_block (block, &ir->block_list) {
      if(ir->gow78 && block==ir3_after_preamble(ir))main78=true;
      foreach_instr (instr, &block->instr_list) {
         if (instr->barrier_class) {
            add_barrier_deps(block, instr, main78?ir->gow78:0);
            progress = true;
         }

""")
replace_ir("ir3_postsched.c",r""" */

struct ir3_postsched_ctx {
   struct ir3 *ir;

   struct ir3_shader_variant *v;
""",r""" */

struct ir3_postsched_ctx {
   bool main78;
   struct ir3 *ir;

   struct ir3_shader_variant *v;
""")
replace_ir("ir3_postsched.c",r"""   /* Reward critical paths and newly unlocked consumers, while
    * accounting for mandatory delays and outstanding asynchronous work.
    * Sync flags were computed for every ready node above. */
   const struct gow53_policy *policy=gow53_policy_for(ctx->v->shader_options.gow53);
   const unsigned input52=policy->inputs, cost52=policy->expensive, soft52=policy->penalty;
   if(input52>=3) {
""",r"""   /* Reward critical paths and newly unlocked consumers, while
    * accounting for mandatory delays and outstanding asynchronous work.
    * Sync flags were computed for every ready node above. */
   const unsigned search78=ctx->ir->gow78;
   if (ctx->main78 && !ctx->v->binning_pass && ((search78 >> 13) & 63u)) {
      unsigned mode = (search78 >> 13) & 63u;
      int64_t best = INT64_MIN;
      foreach_sched_node(n, &ctx->dag->heads) {
         int ready=0;
         util_dynarray_foreach (&n->dag.edges, struct dag_edge, edge) {
            struct ir3_postsched_node *child=(struct ir3_postsched_node*)edge->child;
            if (child->dag.parent_count==1) ready+=is_sy_producer(child->instr)?8:2;
            else if(child->dag.parent_count==2) ready++;
         }
         int ss=has_ss_src(n->instr)?bd->ss_delay:0;
         int sy=has_sy_src(n->instr)?bd->sy_delay:0;
         int64_t score=(int64_t)n->max_delay*((mode&1)?1:4) + ready*((mode&2)?4:0);
         score-=(int64_t)n->delay*((mode&4)?512:28);
         score-=ss*((mode&8)?12:96)+sy*((mode&16)?48:10);
         if(is_sy_producer(n->instr))score+=bd->sy_delay?256:((mode&32)?-16:80);
         if(is_ss_producer(n->instr))score+=bd->ss_delay?48:((mode&32)?-16:12);
         if(!chosen||score>best){best=score;chosen=n;}
      }
      if(chosen)return chosen->instr;
   }
   const struct gow53_policy *policy=gow53_policy_for(ctx->v->shader_options.gow53);
   const unsigned input52=policy->inputs, cost52=policy->expensive, soft52=policy->penalty;
   if(input52>=3) {
""")
replace_ir("ir3_postsched.c",r"""sched_block(struct ir3_postsched_ctx *ctx, struct ir3_block *block)
{
   ctx->block = block;
   struct ir3_postsched_block_data *bd =
      rzalloc(ctx->mem_ctx, struct ir3_postsched_block_data);
   block->data = bd;
""",r"""sched_block(struct ir3_postsched_ctx *ctx, struct ir3_block *block)
{
   ctx->block = block;
   if(ctx->ir->gow78 && block==ir3_after_preamble(ctx->ir))ctx->main78=true;
   struct ir3_postsched_block_data *bd =
      rzalloc(ctx->mem_ctx, struct ir3_postsched_block_data);
   block->data = bd;
""")

# Mixed stage masks must not take the BR/BV shortcut just because
# one bit matched. In particular, preserve indirect command ordering.
p=root/'tu_cmd_buffer.cc'
s=p.read_text()
old="""       (b.srcStageMask & (war | VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT |
                          VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT |
                          VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT |
                          VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT))) {"""
new="""       b.srcStageMask && !(b.srcStageMask &
          ~(war | VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT |
                  VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT))) {"""
p.write_text(change(s,old,new))
