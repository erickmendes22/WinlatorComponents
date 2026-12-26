// SPDX-License-Identifier: MIT
#pragma once
namespace gow65_vote {
static nir_def *bit(nir_builder *b,nir_scalar x,nir_scalar y,unsigned depth,unsigned &budget){
 if(!depth||!budget)return nullptr;
 --budget;
 x=nir_scalar_chase_movs(x);y=nir_scalar_chase_movs(y);
 if(x.def->bit_size!=32||y.def->bit_size!=32)return nullptr;
 if(x.def==y.def&&x.comp==0&&y.comp==1){
   auto *v=nir_def_as_intrinsic_or_null(x.def);
   if(v&&v->intrinsic==nir_intrinsic_ballot&&v->instr.block==nir_cursor_current_block(b->cursor)&&
      v->src[0].ssa->bit_size==1&&v->src[0].ssa->num_components==1)return v->src[0].ssa;
 }
 if(!nir_scalar_is_alu(x)||!nir_scalar_is_alu(y))return nullptr;
 auto op=nir_scalar_alu_op(x);
 if(op!=nir_scalar_alu_op(y)||(op!=nir_op_iand&&op!=nir_op_ior&&op!=nir_op_ixor&&op!=nir_op_inot))return nullptr;
 auto *a=bit(b,nir_scalar_chase_alu_src(x,0),nir_scalar_chase_alu_src(y,0),depth-1,budget);
 if(!a)return nullptr;
 if(op==nir_op_inot)return nir_inot(b,a);
 auto *d=bit(b,nir_scalar_chase_alu_src(x,1),nir_scalar_chase_alu_src(y,1),depth-1,budget);
 if(!d)return nullptr;
 return op==nir_op_iand?nir_iand(b,a,d):op==nir_op_ior?nir_ior(b,a,d):nir_ixor(b,a,d);
}
static nir_shader *make(nir_shader *s,ir3_compiler*c,const ir3_shader_options&o){
 if(s->info.stage!=MESA_SHADER_COMPUTE||c->gen!=8)return nullptr;
 unsigned size,max;ir3_shader_get_subgroup_size(c,&o,s->info.stage,&size,&max);
 if(!max||max>128 || o.api_wavesize==IR3_HALF_ONLY)return nullptr;
 auto *impl=nir_shader_get_entrypoint(s);
 bool possible=false;
 nir_foreach_block(block,impl)nir_foreach_instr(i,block)
  if(i->type==nir_instr_type_intrinsic&&nir_instr_as_intrinsic(i)->intrinsic==nir_intrinsic_inverse_ballot)possible=true;
 if(!possible)return nullptr;
 auto *n=nir_shader_clone(ralloc_parent(s),s);
 impl=nir_shader_get_entrypoint(n);
 unsigned budget=4096,hits=0;
 nir_foreach_block(block,impl){
  nir_foreach_instr_safe(i,block){
   if(i->type!=nir_instr_type_intrinsic)continue;
   auto *v=nir_instr_as_intrinsic(i);
   if(v->intrinsic!=nir_intrinsic_inverse_ballot||v->src[0].ssa->num_components<2)continue;
   // Every high word must be literal zero if a lane above 63 may execute.
   if(max>64){
      auto *mask=v->src[0].ssa;
      if(mask->num_components!=4 || !nir_scalar_is_zero(nir_scalar_resolved(mask,2)) ||
         !nir_scalar_is_zero(nir_scalar_resolved(mask,3)))continue;
   }
   auto b=nir_builder_at(nir_before_instr(i));
   auto *val=bit(&b,{v->src[0].ssa,0},{v->src[0].ssa,1},9,budget);
   if(val && max>64)val=nir_iand(&b,val,nir_ult_imm(&b,nir_load_subgroup_invocation(&b),64));
   if(val){nir_def_replace(&v->def,val);++hits;}
  }
 }
 if(!hits){ralloc_free(n);return nullptr;}
 nir_progress(true,impl,nir_metadata_control_flow);
 nir_opt_dce(n);nir_opt_cse(n);nir_opt_dce(n);
 nir_shader_gather_info(n,impl);nir_validate_shader(n,"CS mask");
 return n;
}
}
