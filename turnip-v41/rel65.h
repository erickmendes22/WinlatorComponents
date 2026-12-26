// SPDX-License-Identifier: MIT
#pragma once
#include "nir/nir_builder.h"
namespace rel65 {
struct entry{nir_def *var,*val,*tail; unsigned id;};
static bool get(nir_def *d,entry& e){
 if(d->num_components!=1||d->bit_size!=32||nir_def_instr(d)->type!=nir_instr_type_alu)return false;
 auto *s=nir_instr_as_alu(nir_def_instr(d)); if(s->op!=nir_op_bcsel)return false;
 for(unsigned k=0;k<3;k++)if(s->src[k].swizzle[0]||s->src[k].src.ssa->num_components!=1)return false;
 auto *cond=s->src[0].src.ssa;
 if(nir_def_instr(cond)->type!=nir_instr_type_alu)return false;
 auto *eq=nir_instr_as_alu(nir_def_instr(cond));
 if(eq->op!=nir_op_ieq||!nir_src_is_const(eq->src[1].src)||eq->src[0].src.ssa->bit_size!=32)return false;
 for(unsigned k=0;k<2;k++)if(eq->src[k].swizzle[0]||eq->src[k].src.ssa->num_components!=1)return false;
 e={eq->src[0].src.ssa,s->src[1].src.ssa,s->src[2].src.ssa,unsigned(nir_src_as_uint(eq->src[1].src))};
 return true;
}
static bool run(nir_shader *s){
 if(s->info.stage!=MESA_SHADER_COMPUTE)return false;
 auto *impl=nir_shader_get_entrypoint(s);unsigned n=0;
 nir_foreach_block(b,impl){
  nir_foreach_instr_safe(i,b){
   if(i->type!=nir_instr_type_alu)continue;
   auto *a=nir_instr_as_alu(i);entry outer{},inner{};
   if(!get(&a->def,outer)||!get(outer.val,inner)||outer.var!=inner.var)continue;
   // True branch fixes the register number, so forward exactly one of the two operands.
   nir_src_rewrite(&a->src[1].src,outer.id==inner.id?inner.val:inner.tail);
   ++n;
  }
 }
 if(n){nir_progress(true,impl,nir_metadata_control_flow);nir_opt_cse(s);nir_opt_dce(s);}
 return n;
}
}
