// SPDX-License-Identifier: MIT
#pragma once
#include <array>
// Generic scheduling search on the exact final NIR, not a source hash alias.
// R60's proven exact and portable choices remain baseline candidates.
namespace gow61 {
struct Candidate { nir_shader *nir=nullptr; unsigned mode=0; unsigned backend=0; };
struct Plan { std::array<Candidate,11> variants{}; unsigned count=0; };
static bool partition_equivalent(const std::vector<gow60::Block>& before,bool writes) {
   auto boundary=[&](nir_instr *i){return nir_instr_can_change_active_invocations(i) || (writes && gow60::fixed(i));};
   for(const auto &block:before) {
      std::unordered_map<nir_instr*,unsigned> partition;
      unsigned epoch=0;
      for(const auto &n:block.nodes) {
         partition.emplace(n.instr,epoch);
         if(boundary(n.instr))++epoch;
      }
      epoch=0;
      nir_foreach_instr(i,block.block) {
         auto it=partition.find(i);
         if(it==partition.end() || it->second!=epoch)return false;
         if(boundary(i))++epoch;
      }
   }
   return true;
}
static nir_shader *candidate(nir_shader *s,unsigned mode,std::vector<unsigned>* order=nullptr) {
   auto *n=nir_shader_clone(ralloc_parent(s),s);
   std::vector<gow60::Block> before;
   if(!gow60::snapshot(n,before)){ralloc_free(n);return nullptr;}
   switch(mode) {
      case 4: nir_opt_group_loads(n,nir_group_all,64);break;
      case 128: nir_opt_group_loads(n,nir_group_all,128);break;
      case 256: nir_opt_group_loads(n,nir_group_same_resource_only,128);break;
      case 512: nir_opt_group_loads(n,nir_group_all,16);break;
      case 1024: nir_opt_group_loads(n,nir_group_all,512);break;
      case 2048: nir_opt_move(n,nir_move_all);nir_opt_group_loads(n,nir_group_all,128);break;
      case 16: nir_opt_move(n,(nir_move_options)(nir_move_load_ssbo|nir_move_load_ubo|nir_move_load_global|nir_move_load_input|nir_move_tex_load|nir_move_tex_sample|nir_move_load_image));break;
      case 64: nir_opt_move(n,nir_move_all);break;
      default:ralloc_free(n);return nullptr;
   }
   bool changed=false;
   if(!gow60::equivalent(n,before,changed,order)||!changed||!partition_equivalent(before,s->info.writes_memory)) {
      ralloc_free(n);return nullptr;
   }
   nir_validate_shader(n,"GOW61 verified local scheduling");
   return n;
}
static Plan prepare(nir_shader *s,unsigned known) {
   Plan p;
   if(known) {
      if(auto *n=gow60::make_candidate(s,known))p.variants[p.count++]={n,known};
   }
   // Fragment interlock and framebuffer fetch stay on
   // the baseline path. Generic compute may write, but no instruction may
   // cross any non-speculatable instruction when writes_memory is set.
   // All stages preserve the epoch around active-invocation changes.
   if(s->info.stage!=MESA_SHADER_VERTEX && s->info.stage!=MESA_SHADER_FRAGMENT &&
      s->info.stage!=MESA_SHADER_COMPUTE)return p;
   if(s->xfb_info)return p;
   if(s->info.stage==MESA_SHADER_FRAGMENT &&
      (s->info.fs.uses_fbfetch_output ||
       s->info.fs.pixel_interlock_ordered || s->info.fs.pixel_interlock_unordered ||
       s->info.fs.sample_interlock_ordered || s->info.fs.sample_interlock_unordered))return p;
   unsigned instructions=0,loads=0;
   nir_foreach_block(b,nir_shader_get_entrypoint(s)) {
      nir_foreach_instr(i,b) {
         ++instructions;
         if(i->type==nir_instr_type_tex)++loads;
         if(i->type==nir_instr_type_intrinsic && nir_instr_def(i) &&
            nir_intrinsic_can_reorder(nir_instr_as_intrinsic(i)))++loads;
      }
   }
   if(instructions<24 || instructions>8192 || loads<2)return p;
   // Bounded search: at most 4 NIR candidates plus 6 backend candidates even on cold cache.
   const unsigned modes[]={4,64,16,128,256,512,1024,2048};
   // Movement-only passes on clones of the same input. Keep the original
   // search budget and stable order even if a slot duplicates a prior schedule.
   std::array<std::vector<unsigned>,4> schedules;
   unsigned slots=0;
   for(unsigned m:modes) {
      if(m==known)continue;
      if(p.count==p.variants.size() || p.count>=4+(known!=0))break;
      if(slots == schedules.size())break;
      auto &order=schedules[slots];
      order.clear();
      if(auto *n=candidate(s,m,&order)){
         bool duplicate=false;
         for(unsigned j=0;j<slots;++j)duplicate |= schedules[j]==order;
         ++slots;
         if(duplicate){ralloc_free(n);continue;}
         p.variants[p.count++]={n,m};
      }
   }
   // Backend-only alternatives keep NIR byte-for-byte unchanged. Existing IR3
   // profile knobs rank legal DAG heads and alter compiler cost heuristics.
   // Their option is included in the disk-cache key by the R61 integration.
   for(unsigned id:{7u,17u,24u,19u,33u}) {
      if(p.count==p.variants.size())break;
      p.variants[p.count++]={nir_shader_clone(ralloc_parent(s),s),4096+id,id};
   }
   return p;
}
struct Result { unsigned tried=0,accepted=0,selected=0; uint64_t before=0,after=0; };
static const ir3_shader_variant *choose(const ir3_shader_variant *base,Plan &p,
      ir3_compiler *c,const ir3_shader_options *opts,const ir3_shader_key *key,
      bool executable,Result &r) {
   if(base)r.before=gow60::cost(base->info);
   for(unsigned i=0;i<p.count;++i) {
      bool hit=false;
      ++r.tried;
      auto options=*opts;
      if(p.variants[i].backend)options.gow53=p.variants[i].backend;
      base=gow60::choose(base,p.variants[i].nir,c,&options,key,executable,hit);
      if(hit){++r.accepted;r.selected=p.variants[i].mode;}
   }
   if(base)r.after=gow60::cost(base->info);
   return base;
}
}
