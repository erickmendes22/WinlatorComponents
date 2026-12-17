/* SPDX-License-Identifier: MIT */
/* Experimental offline probe. Does not assess robust-buffer behaviour. */
static nir_def *addr_base(nir_intrinsic_instr *v, unsigned *offs)
{
   if(v->intrinsic!=nir_intrinsic_load_ssbo_ir3 || v->def.num_components!=1 ||
      v->def.bit_size!=32 || nir_intrinsic_offset_shift(v)!=2 ||
      nir_intrinsic_base(v) || v->src[1].ssa!=v->src[2].ssa) return NULL;
   unsigned access=nir_intrinsic_access(v);
   if(!(access&ACCESS_CAN_REORDER)||!(access&ACCESS_NON_WRITEABLE)||
      (access&(ACCESS_VOLATILE|ACCESS_COHERENT)))return NULL;
   nir_alu_instr *shr=er13_op(v->src[1].ssa,nir_op_ushr);
   if(!shr||!nir_src_is_const(shr->src[1].src)||nir_src_as_uint(shr->src[1].src)!=2)return NULL;
   nir_alu_instr *add=er13_op(shr->src[0].src.ssa,nir_op_iadd);
   if(!add)return NULL;
   for(int i=0;i<2;i++)
      if(nir_src_is_const(add->src[i].src)){
         *offs=nir_src_as_uint(add->src[i].src);
         return add->src[1-i].src.ssa;
      }
   return NULL;
}
static bool join_adjacent(nir_shader *s){
  nir_function_impl *impl=nir_shader_get_entrypoint(s);
  nir_builder b=nir_builder_create(impl);
  bool progress=false;
  nir_foreach_block(block,impl){
     nir_intrinsic_instr *a=NULL;
     nir_def *ptr=NULL;
     unsigned low=0;
     nir_foreach_instr_safe(i,block){
        if(i->type!=nir_instr_type_intrinsic)continue;
        nir_intrinsic_instr *v=nir_instr_as_intrinsic(i);
        unsigned high=0;
        nir_def *rhs=addr_base(v,&high);
        if(!rhs){a=NULL;continue;}
        if(a && ptr==rhs && a->src[0].ssa==v->src[0].ssa &&
           nir_intrinsic_access(v)==nir_intrinsic_access(a) &&
           (high==low+4u || (getenv("REVERSE") && low==high+4u))){
           bool rev=low==high+4u;
           nir_intrinsic_instr *first=rev?v:a;
           if(nir_intrinsic_align(first)>=8){
              b.cursor=nir_before_instr(&a->instr);
              nir_def *o=a->src[1].ssa;
              if(rev)o=nir_iadd_imm(&b,o,-1);
              nir_def *read=nir_load_ssbo_ir3(&b,2,32,a->src[0].ssa,o,o,
                 .base=0,.access=nir_intrinsic_access(a),.align_mul=8,.align_offset=0,.offset_shift=2);
              nir_def_rewrite_uses(&a->def,nir_channel(&b,read,rev?1:0));
              nir_def_rewrite_uses(&v->def,nir_channel(&b,read,rev?0:1));
              a=NULL;progress=true;continue;
           }
        }
        a=v;ptr=rhs;low=high;
     }
  }
  if(progress){nir_progress(true,impl,nir_metadata_control_flow);nir_opt_dce(s);}
  return progress;
}
