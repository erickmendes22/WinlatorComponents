// SPDX-License-Identifier: MIT
#pragma once
#include "nir/nir_builder.h"
namespace lane65 {
static int part(nir_scalar src){
 if(!nir_scalar_is_alu(src)||nir_scalar_alu_op(src)!=nir_op_bit_count)return -1;
 auto mask=nir_scalar_chase_alu_src(src,0);
 if(mask.def->bit_size!=32||mask.comp>1)return -1;
 auto *intr=nir_def_as_intrinsic_or_null(mask.def);
 if(!intr||intr->intrinsic!=nir_intrinsic_load_subgroup_lt_mask)return -1;
 return mask.comp;
}
static nir_scalar explicit_rank(nir_scalar root) {
 nir_scalar halves[2]{};
 unsigned present=0;
 for(unsigned j=0;j<2;++j){
   auto cnt=nir_scalar_chase_alu_src(root,j);
   if(!nir_scalar_is_alu(cnt)||nir_scalar_alu_op(cnt)!=nir_op_bit_count)return {};
   auto half=nir_scalar_chase_alu_src(cnt,0);
   if(!nir_scalar_is_alu(half)||half.def->bit_size!=32)return {};
   auto op=nir_scalar_alu_op(half);
   if(op!=nir_op_unpack_64_2x32_split_x&&op!=nir_op_unpack_64_2x32_split_y)return {};
   present|=op==nir_op_unpack_64_2x32_split_x?1:2;
   halves[j]=nir_scalar_chase_alu_src(half,0);
 }
 if(present!=3||!nir_scalar_equal(halves[0],halves[1])||
    halves[0].def->bit_size!=64||!nir_scalar_is_alu(halves[0])||
    nir_scalar_alu_op(halves[0])!=nir_op_iadd)return {};
 auto sh=nir_scalar_chase_alu_src(halves[0],0);
 auto neg=nir_scalar_chase_alu_src(halves[0],1);
 if(!nir_scalar_is_const(neg)||nir_scalar_as_uint(neg)!=UINT64_MAX||
    !nir_scalar_is_alu(sh)||nir_scalar_alu_op(sh)!=nir_op_ishl)return {};
 auto one=nir_scalar_chase_alu_src(sh,0);
 auto idx=nir_scalar_chase_alu_src(sh,1);
 if(!nir_scalar_is_const(one)||nir_scalar_as_uint(one)!=1||idx.def->bit_size!=32)return {};
 return idx;
}
static bool run(nir_shader *s) {
 if(s->info.stage!=MESA_SHADER_COMPUTE)return false;
 auto *impl=nir_shader_get_entrypoint(s);
 bool progress=false;
 nir_foreach_block(block,impl){
  nir_foreach_instr_safe(ins,block){
   if(ins->type!=nir_instr_type_alu)continue;
   auto *a=nir_instr_as_alu(ins);
   if(a->op!=nir_op_iadd || a->def.bit_size!=32||a->def.num_components!=1)continue;
   nir_scalar root={&a->def,0};
   int lo=part(nir_scalar_chase_alu_src(root,0)),hi=part(nir_scalar_chase_alu_src(root,1));
   bool native=lo>=0&&hi>=0&&lo!=hi;
   auto idx=native?nir_scalar{}:explicit_rank(root);
   if(!native&&!idx.def)continue;
   auto b=nir_builder_at(nir_before_instr(ins));
   // LT mask enumerates every lower invocation, irrespective of activity.
   // Only bits [0,63] of the mask contribute, even for subgroups of 128.
   auto *v=native?nir_umin_imm(&b,nir_load_subgroup_invocation(&b),64):
      nir_iand_imm(&b,nir_channel(&b,idx.def,idx.comp),63);
   nir_def_replace(&a->def,v);progress=true;
  }
 }
 if(progress){
   nir_progress(true,impl,nir_metadata_control_flow);
   nir_opt_cse(s);nir_opt_dce(s);
   nir_shader_gather_info(s,impl);
 }
 return progress;
}
}
