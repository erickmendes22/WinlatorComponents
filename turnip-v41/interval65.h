// SPDX-License-Identifier: MIT
#pragma once
#include "nir/nir_builder.h"
namespace interval65 {
struct bounds{nir_scalar index; uint32_t first,last;};
static bool span(nir_scalar x,bounds& r,unsigned depth,unsigned& left) {
 if(x.def->bit_size!=1 || !depth || !left || !nir_scalar_is_alu(x))return false;
 --left;
 auto op=nir_scalar_alu_op(x);
 if(op!=nir_op_ior&&op!=nir_op_ieq&&op!=nir_op_uge&&op!=nir_op_ult)return false;
 auto a=nir_scalar_chase_alu_src(x,0),b=nir_scalar_chase_alu_src(x,1);
 if(op==nir_op_ior){
  bounds l{},h{};
  if(!span(a,l,depth-1,left)||!span(b,h,depth-1,left)||
     !nir_scalar_equal(l.index,h.index)||uint64_t(l.last)+1<h.first||uint64_t(h.last)+1<l.first)return false;
  r={l.index,MIN2(l.first,h.first),MAX2(l.last,h.last)};return true;
 }
 if(a.def->bit_size!=32||b.def->bit_size!=32||nir_scalar_is_const(a)==nir_scalar_is_const(b))return false;
 bool reverse=nir_scalar_is_const(a);
 uint32_t k=nir_scalar_as_uint(reverse?a:b);
 r.index=reverse?b:a;
 if(op==nir_op_ieq){r.first=r.last=k;return true;}
 if(op==nir_op_ult){
  if((reverse&&k==UINT32_MAX)||(!reverse&&!k))return false;
  r.first=reverse?k+1:0;r.last=reverse?UINT32_MAX:k-1;
 }else{
  r.first=reverse?0:k;r.last=reverse?k:UINT32_MAX;
 }
 return true;
}
static bool run(nir_shader *s){
 auto *impl=nir_shader_get_entrypoint(s);unsigned count=0,budget=4096;
 nir_foreach_block(block,impl){
  nir_foreach_instr_reverse_safe(i,block){
   if(i->type!=nir_instr_type_alu)continue;
   auto *a=nir_instr_as_alu(i);
   if(!budget||a->op!=nir_op_ior||a->def.bit_size!=1||a->def.num_components!=1||nir_def_is_unused(&a->def))continue;
   bounds r{};
   if(!span(nir_scalar{&a->def,0},r,12,budget))continue;
   auto b=nir_builder_at(nir_before_instr(i));auto *x=nir_channel(&b,r.index.def,r.index.comp);
   auto *cond=nir_uge(&b,nir_imm_int(&b,r.last-r.first),nir_iadd_imm(&b,x,-int64_t(r.first)));
   nir_def_replace(&a->def,cond);++count;
  }
 }
 if(count){
  nir_progress(true,impl,nir_metadata_control_flow);
  nir_opt_dce(s);nir_opt_constant_folding(s);nir_opt_cse(s);nir_opt_dce(s);
 }
 return count;
}
}
