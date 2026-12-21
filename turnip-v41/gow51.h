// SPDX-License-Identifier: MIT
#pragma once
#include "gow50.h"
namespace gow51 {
static unsigned run(nir_shader *s) {
   auto *impl=nir_shader_get_entrypoint(s);
   unsigned n=0;
   nir_foreach_block(b,impl){
      nir_foreach_instr_safe(ins,b){
         if(ins->type!=nir_instr_type_alu)continue;
         auto *eq=gow50::op(&nir_instr_as_alu(ins)->def,nir_op_ieq);
         if(!eq || eq->def.bit_size!=1)continue;
         for(unsigned j=0;j<2;j++){
            auto *add=gow50::op(eq->src[j].src.ssa,nir_op_iadd);
            auto c=eq->src[1-j].src;
            if(!add || add->def.bit_size!=32 || !nir_src_is_const(c) ||
               !gow50::imm(add->src[1].src.ssa,1))continue;
            auto builder=nir_builder_at(nir_before_instr(ins));
            nir_def_replace(&eq->def,nir_ieq_imm(&builder,add->src[0].src.ssa,nir_src_as_uint(c)-1u));
            n++;
            break;
         }
      }
   }
   if(n){
      nir_progress(true,impl,nir_metadata_control_flow);
      nir_opt_cse(s);
      nir_opt_dce(s);
   }
   return n;
}
}
namespace gow51 {
// Schedule only the load shapes checked offline. Do not change texture
// coordinates, filtering, output formats, precision, or depth semantics.
static void tune(nir_shader *s) {
   const bool cs=s->info.stage==MESA_SHADER_COMPUTE;
   if(cs && (s->info.workgroup_size_variable || s->info.workgroup_size[0]!=64 ||
      s->info.workgroup_size[1]!=1 || s->info.workgroup_size[2]!=1))return;
   if(!cs && (s->info.stage!=MESA_SHADER_FRAGMENT || s->info.fs.uses_fbfetch_output ||
      s->info.fs.color_is_dual_source))return;
   unsigned tex=0,lod=0,eq=0,loads=0,colors=0,span=0,folds=0;
   nir_foreach_block(b,nir_shader_get_entrypoint(s)){
      nir_foreach_instr(ins,b){
         if(ins->type==nir_instr_type_tex) {
            auto op=nir_instr_as_tex(ins)->op;
            tex+=op==nir_texop_tex;
            lod+=op==nir_texop_txl;
         }else if(ins->type==nir_instr_type_alu) {
            eq+=nir_instr_as_alu(ins)->op==nir_op_ieq;
         }else if(ins->type==nir_instr_type_intrinsic) {
            auto *i=nir_instr_as_intrinsic(ins);
            loads+=i->intrinsic==nir_intrinsic_load_ssbo;
            if(i->intrinsic==nir_intrinsic_store_output) {
               unsigned loc=nir_intrinsic_io_semantics(i).location;
               if(loc<FRAG_RESULT_DATA0 || loc>FRAG_RESULT_DATA4)return;
               colors|=1u<<(loc-FRAG_RESULT_DATA0);
            }
         }
      }
   }
   if(cs && (eq==73 || eq==87)){
      folds=run(s);
      if(folds && eq==73)span=4;
   }else if(!cs && colors==31){
      if(loads==39 && lod==1){
         if(tex==23)span=16;
         if(tex==22)span=32;
         if(tex==14 || tex==11)span=4;
      }
      if(loads==29 && !lod && (tex==14 || tex==11))span=tex==14?8:4;
      if(loads==43 && lod==1 && tex==21)span=16;
      if(loads==43 && lod==7 && tex==26)span=64;
      if(loads==49 && lod==1 && tex==27)span=128;
   }
   const bool moved=span && nir_opt_group_loads(s,nir_group_all,span);
   if(folds || moved){
      static thread_local unsigned count;
      if(++count<=48)fprintf(stderr,"GOW51 NIR cs=%d eq=%u folds=%u span=%u moved=%d\\n",int(cs),eq,folds,span,int(moved));
   }
}
}
