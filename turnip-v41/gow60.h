// SPDX-License-Identifier: MIT
#pragma once
#include <vector>
#include <unordered_map>
#include "ir3/ir3_shader.h"
#include "ir3/ir3_nir.h"
// The historical exact lowered signature remains the first choice.
// A portable policy is restricted to verified, block-local scheduling passes;
// it never substitutes algebraic changes on an unrecognised lowered shader.
namespace gow60 {
struct Node { nir_instr *instr; std::vector<nir_def*> src; bool fixed; };
struct Block { nir_block *block; std::vector<Node> nodes; };
static bool sources(nir_src *src,void *data) {
   static_cast<std::vector<nir_def*>*>(data)->push_back(src->ssa);
   return true;
}
static bool fixed(nir_instr *i) {
   return !nir_instr_can_speculate(i);
}
static unsigned portable_mode(nir_shader *s) {
   if(s->info.stage!=MESA_SHADER_VERTEX || s->info.writes_memory || s->xfb_info)
      return 0;
   char key[68];
   for(unsigned i=0;i<32;++i)snprintf(key+i*2,3,"%02x",s->info.source_blake3[i]);
   memcpy(key+64,"-0-",4);
   unsigned mode=0;
   // Exact source digest and stage, never shader ID, opcode similarity or wildcard.
   for(const auto &e:gow59::table){
      if(strncmp(key,e.key,67))continue;
      if(e.mode!=4 && e.mode!=16 && e.mode!=64)return 0;
      if(mode && mode!=e.mode)return 0;
      mode=e.mode;
   }
   return mode;
}
static bool snapshot(nir_shader *s,std::vector<Block>& blocks) {
   unsigned n=0;
   nir_foreach_function_impl(impl,s) {
      if(impl!=nir_shader_get_entrypoint(s))return false;
      nir_foreach_block(b,impl) {
         Block out{b,{}};
         nir_foreach_instr(i,b) {
            if(++n>32768)return false;
            Node node{i,{},fixed(i)};
            nir_foreach_src(i,sources,&node.src);
            out.nodes.push_back(std::move(node));
         }
         blocks.push_back(std::move(out));
      }
   }
   return n!=0;
}
static bool equivalent(nir_shader *s,const std::vector<Block>& before,bool& changed, std::vector<unsigned>* order=nullptr) {
   size_t block_index=0;
   changed=false;
   nir_foreach_function_impl(impl,s) {
      if(impl!=nir_shader_get_entrypoint(s))return false;
      nir_foreach_block(b,impl) {
         if(block_index>=before.size() || before[block_index].block!=b)return false;
         const auto &old=before[block_index++].nodes;
         std::unordered_map<nir_instr*,size_t> pos;
         std::vector<nir_instr*> ordered;
         for(size_t j=0;j<old.size();++j)pos.emplace(old[j].instr,j);
         size_t seq=0,next_fixed=0;
         nir_foreach_instr(i,b) {
            auto k=pos.find(i);
            if(k==pos.end() || seq>=old.size())return false;
            const auto &node=old[k->second];
            std::vector<nir_def*> src;
            nir_foreach_src(i,sources,&src);
            if(src!=node.src || fixed(i)!=node.fixed)return false;
            if(node.fixed){
               while(next_fixed<old.size() && !old[next_fixed].fixed)++next_fixed;
               if(next_fixed>=old.size() || old[next_fixed++].instr!=i)return false;
            }
            if(order)order->push_back(unsigned(k->second));
            changed|=old[seq++].instr!=i;
            ordered.push_back(i);
            pos.erase(k);
         }
         if(seq!=old.size() || !pos.empty())return false;
         // SSA dependencies in this block must still precede their uses.
         // Phi operands belong to predecessor edges, not instruction order.
         for(size_t j=0;j<ordered.size();++j)pos.emplace(ordered[j],j);
         for(size_t j=0;j<ordered.size();++j){
            if(ordered[j]->type==nir_instr_type_phi)continue;
            std::vector<nir_def*> src;
            nir_foreach_src(ordered[j],sources,&src);
            for(auto *d:src){
               if(!d)return false;
               auto it=pos.find(nir_def_instr(d));
               if(it!=pos.end() && it->second>=j)return false;
            }
         }
      }
   }
   return block_index==before.size();
}
static nir_shader *make_candidate(nir_shader *s,unsigned mode) {
   if(mode!=4 && mode!=16 && mode!=64)return nullptr;
   nir_shader *candidate=nir_shader_clone(ralloc_parent(s),s);
   std::vector<Block> before;
   if(!snapshot(candidate,before)){ralloc_free(candidate);return nullptr;}
   if(mode==4)nir_opt_group_loads(candidate,nir_group_all,64);
   if(mode==16)nir_opt_move(candidate,(nir_move_options)(nir_move_load_ssbo|nir_move_load_ubo|nir_move_load_global|nir_move_load_input|nir_move_tex_load|nir_move_tex_sample|nir_move_load_image));
   if(mode==64)nir_opt_move(candidate,nir_move_all);
   bool changed=false;
   if(!equivalent(candidate,before,changed)||!changed){ralloc_free(candidate);return nullptr;}
   // These Mesa passes only move original instructions within a block.
   // The verifier checks identical instructions, SSA sources and fixed order.
   nir_validate_shader(candidate,"GOW60 portable schedule");
   return candidate;
}
static uint64_t cost(const ir3_info &i) {
   // Compiler-internal cycle proxy, not measured GPU time.
   return uint64_t(i.instrs_count)+i.sstall+i.systall;
}
static bool nonregress(const ir3_shader_variant *a,const ir3_shader_variant *b,bool &gain,unsigned extra71=0) {
   if(!a || !b)return false;
   const auto &x=a->info,&y=b->info;
   if(a->type!=b->type || a->outputs_count!=b->outputs_count ||
      a->inputs_count!=b->inputs_count || a->has_kill!=b->has_kill ||
      a->writes_pos!=b->writes_pos || a->writes_psize!=b->writes_psize ||
      a->writes_smask!=b->writes_smask || a->writes_viewport!=b->writes_viewport ||
      a->writes_stencilref!=b->writes_stencilref || a->writes_shading_rate!=b->writes_shading_rate ||
      a->output_size!=b->output_size || a->view_count!=b->view_count ||
      a->total_in!=b->total_in || a->sysval_in!=b->sysval_in ||
      a->constant_data_size!=b->constant_data_size || b->pvtmem_size>a->pvtmem_size ||
      b->constlen>a->constlen || y.max_waves<x.max_waves ||
      y.stp_count+y.ldp_count>x.stp_count+x.ldp_count ||
      y.subgroup_size!=x.subgroup_size || y.double_threadsize!=x.double_threadsize ||
      y.instrs_count>x.instrs_count+extra71 || cost(y)>cost(x))return false;
   for(unsigned j=0;j<a->outputs_count;++j){
      const auto &u=a->outputs[j], &v=b->outputs[j];
      if(u.slot!=v.slot || u.view!=v.view || u.half!=v.half ||
         u.aliased_components!=v.aliased_components)return false;
   }
   for(unsigned j=0;j<a->inputs_count;++j){
      const auto &u=a->inputs[j], &v=b->inputs[j];
      if(u.slot!=v.slot || u.compmask!=v.compmask || u.sysval!=v.sysval ||
         u.inloc!=v.inloc || u.half!=v.half)return false;
   }
   gain|=cost(y)*100<=cost(x)*99 && cost(y)<cost(x);
   return true;
}
static bool prefer(const ir3_shader_variant *a,const ir3_shader_variant *b) {
   bool gain=false;
   if(!nonregress(a,b,gain))return false;
   if(bool(a->binning)!=bool(b->binning))return false;
   if(a->binning && !nonregress(a->binning,b->binning,gain))return false;
   if(ir3_exceeds_safe_constlen(a)||ir3_exceeds_safe_constlen(b))return false;
   return gain;
}
static const ir3_shader_variant *choose(const ir3_shader_variant *base,nir_shader *candidate,
      ir3_compiler *c,const ir3_shader_options *opts,const ir3_shader_key *key,
      bool executable,bool &accepted) {
   accepted=false;
   if(!candidate)return base;
   if(!base){ralloc_free(candidate);return base;}
   auto *alt_shader=ir3_shader_from_nir(c,candidate,opts);
   auto *alt=ir3_shader_create_variant(alt_shader,key,executable);
   accepted=prefer(base,alt);
   ir3_shader_destroy(alt_shader);
   if(accepted){ralloc_free(const_cast<ir3_shader_variant*>(base));return alt;}
   if(alt)ralloc_free(alt);
   return base;
}
}
