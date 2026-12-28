// SPDX-License-Identifier: MIT
#pragma once
#include "nir/nir_builder.h"
static nir_alu_instr* logic79(nir_def*x,nir_op k){
 if(x->bit_size!=1||x->num_components!=1||nir_def_instr(x)->type!=nir_instr_type_alu)return NULL;
 nir_alu_instr *a=nir_instr_as_alu(nir_def_instr(x));
 if(a->op!=k)return NULL;
 for(unsigned j=0;j<nir_op_infos[k].num_inputs;j++)
   if(a->src[j].src.ssa->num_components!=1||a->src[j].swizzle[0])return NULL;
 return a;
}
static bool imply79(nir_shader*s){
 if(s->info.stage!=MESA_SHADER_FRAGMENT||!s->info.fs.uses_discard||s->info.writes_memory)return false;
 nir_function_impl *impl=nir_shader_get_entrypoint(s);
 unsigned changed=0;
 nir_foreach_block(join,impl){
  nir_cf_node *prev=nir_cf_node_prev(&join->cf_node);
  if(!prev||prev->type!=nir_cf_node_if||nir_block_num_preds(join)!=2)continue;
  nir_if *br=nir_cf_node_as_if(prev);
  nir_block *y=nir_if_last_then_block(br),*n=nir_if_last_else_block(br);
  if(y->successors[0]!=join||n->successors[0]!=join||y->successors[1]||n->successors[1])continue;
  nir_if *next=nir_block_get_following_if(join);
  if(!next)continue;
  nir_alu_instr *not1=logic79(next->condition.ssa,nir_op_inot);if(!not1)continue;
  nir_alu_instr *both=logic79(not1->src[0].src.ssa,nir_op_iand);if(!both)continue;
  nir_def *partner=both->src[0].src.ssa==br->condition.ssa?both->src[1].src.ssa:
    both->src[1].src.ssa==br->condition.ssa?both->src[0].src.ssa:NULL;
  if(!partner||nir_def_instr(partner)->type!=nir_instr_type_phi||nir_def_instr(partner)->block!=join)continue;
  nir_phi_instr *P=nir_instr_as_phi(nir_def_instr(partner));
  nir_phi_src *ys=nir_phi_get_src_from_block(P,y);if(!ys)continue;
  nir_foreach_instr(i,join){
   if(i->type!=nir_instr_type_phi)break;
   nir_phi_instr *q=nir_instr_as_phi(i);if(q->def.bit_size!=1||q->def.num_components!=1)continue;
   nir_phi_src *a=nir_phi_get_src_from_block(q,y),*b=nir_phi_get_src_from_block(q,n);
   if(!a||!b||!nir_src_is_const(b->src)||!nir_src_as_bool(b->src))continue;
   nir_alu_instr *inv=logic79(a->src.ssa,nir_op_inot);
   if(!inv||inv->src[0].src.ssa!=ys->src.ssa)continue;
   // phi(!x,true) == !(cond && phi(x,anything)).
   nir_def_rewrite_uses(&not1->def,&q->def);
   nir_block *t=nir_if_first_then_block(next);
   if(nir_block_num_preds(t)==1){
    nir_foreach_instr_safe(u,t){
     if(u->type!=nir_instr_type_alu)continue;
     nir_alu_instr *z=logic79(&nir_instr_as_alu(u)->def,nir_op_iand);if(!z)continue;
     for(unsigned j=0;j<2;j++)if(z->src[j].src.ssa==&q->def){
      nir_def_replace(&z->def,z->src[1-j].src.ssa);break;
     }
    }
   }
   changed++;break;
  }
 }
 if(changed){nir_progress(true,impl,nir_metadata_control_flow);nir_opt_dce(s);nir_validate_shader(s,"phi guard");}
 return changed;
}
static bool end79(nir_shader*s){
 if(s->info.stage!=MESA_SHADER_FRAGMENT||!s->info.fs.uses_discard||
   s->info.outputs_written||s->info.writes_memory||s->info.fs.uses_fbfetch_output)return false;
 nir_function_impl *impl=nir_shader_get_entrypoint(s);
 nir_block *join=nir_impl_last_block(impl);
 nir_cf_node *prev=nir_cf_node_prev(&join->cf_node);
 if(!prev||prev->type!=nir_cf_node_if||nir_block_num_preds(join)!=2)return false;
 nir_if *br=nir_cf_node_as_if(prev);
 nir_block *y=nir_if_last_then_block(br),*n=nir_if_last_else_block(br);
 if(y->successors[0]!=join||n->successors[0]!=join||y->successors[1]||n->successors[1]||
    nir_block_ends_in_jump(y)||nir_block_ends_in_jump(n))return false;
 nir_instr *i=nir_block_last_instr(join);if(!i||i->type!=nir_instr_type_intrinsic)return false;
 nir_intrinsic_instr *d=nir_instr_as_intrinsic(i);if(d->intrinsic!=nir_intrinsic_demote_if)return false;
 nir_alu_instr *inv=logic79(d->src[0].ssa,nir_op_inot);
 nir_def *src=inv?inv->src[0].src.ssa:d->src[0].ssa;
 nir_instr *m=nir_def_instr(src);
 if(m->type!=nir_instr_type_phi||m->block!=join||src->bit_size!=1||src->num_components!=1)return false;
 nir_foreach_instr(u,join)if(u!=i&&u->type!=nir_instr_type_phi&&(!inv||u!=&inv->instr))return false;
 nir_phi_instr *phi=nir_instr_as_phi(m);
 nir_phi_src *ya=nir_phi_get_src_from_block(phi,y),*na=nir_phi_get_src_from_block(phi,n);
 if(!ya||!na||!nir_src_is_const(na->src))return false;
 for(unsigned j=0;j<2;j++){
  nir_block *b=j?n:y;
  nir_def *value=nir_phi_get_src_from_block(phi,b)->src.ssa;
  nir_builder build=nir_builder_at(nir_after_block(b));
  nir_demote_if(&build,inv?nir_inot(&build,value):value);
 }
 nir_instr_remove(i);nir_progress(true,impl,nir_metadata_control_flow);
 nir_opt_dce(s);nir_opt_constant_folding(s);nir_opt_algebraic(s);nir_opt_dce(s);
 nir_shader_gather_info(s,impl);nir_validate_shader(s,"terminal demote");
 return true;
}
static bool mad79(nir_shader*s,unsigned mode){
 nir_function_impl *impl=nir_shader_get_entrypoint(s);
 unsigned n=0;
 nir_foreach_block(b,impl)nir_foreach_instr_safe(i,b){
  if(i->type!=nir_instr_type_alu)continue;
  nir_alu_instr *a=nir_instr_as_alu(i);
  if(a->op!=nir_op_fadd||a->def.bit_size!=32||a->def.num_components!=1)continue;
  for(unsigned j=0;j<2;j++){
   unsigned u=j^(mode&1);
   nir_def *d=a->src[u].src.ssa;
   if(d->num_components!=1||d->bit_size!=32||!nir_def_is_alu(d))continue;
   nir_alu_instr *m=nir_instr_as_alu(nir_def_instr(d));
   if(m->op!=nir_op_fmul||(!(mode&2)&&!list_is_singular(&d->uses)))continue;
   nir_alu_instr *v=nir_alu_instr_create(s,nir_op_fmad);
   nir_def_init(&v->instr,&v->def,1,32);
   v->fp_math_ctrl=a->fp_math_ctrl|m->fp_math_ctrl;
   nir_alu_src_copy(&v->src[0],&m->src[0]);
   nir_alu_src_copy(&v->src[1],&m->src[1]);
   nir_alu_src_copy(&v->src[2],&a->src[1-u]);
   nir_instr_insert(nir_before_instr(i),&v->instr);
   nir_def_rewrite_uses(&a->def,&v->def);
   nir_instr_remove(i);n++;break;
  }
 }
 if(n){nir_progress(true,impl,nir_metadata_control_flow);nir_opt_dce(s);nir_validate_shader(s,"mad70");}
 return n;
}
static bool allowed79(nir_instr*i){
 if(i->type==nir_instr_type_alu)return nir_instr_can_speculate(i);
 if(i->type==nir_instr_type_load_const)return true;
 if(i->type==nir_instr_type_intrinsic){
  nir_intrinsic_instr *t=nir_instr_as_intrinsic(i);
  return t->intrinsic==nir_intrinsic_load_const_ir3&&nir_src_is_const(t->src[0]);
 }
 return false;
}
static bool dominates79(nir_src*u,void*d){
 return nir_block_dominates(nir_def_instr(u->ssa)->block,(nir_block*)d);
}
static bool move79(nir_shader*s,unsigned mode){
 nir_function_impl *f=nir_shader_get_entrypoint(s);
 bool progress=false;
 nir_metadata_require(f,nir_metadata_dominance);
 nir_foreach_block(b,f){
  nir_if *t=nir_block_get_following_if(b);
  if(!t)continue;
  nir_intrinsic_instr *op=nir_src_as_intrinsic(t->condition);
  if(op&&(op->intrinsic==nir_intrinsic_preamble_start_ir3||op->intrinsic==nir_intrinsic_elect_any_ir3))continue;
  nir_block *parts[]={nir_if_first_then_block(t),nir_if_first_else_block(t),nir_cf_node_as_block(nir_cf_node_next(&t->cf_node))};
  for(unsigned j=0;j<3;j++){
   nir_block *part=parts[j];
   if(part!=nir_cf_node_as_block(nir_cf_node_next(&t->cf_node))&&!(mode&8))continue;
   unsigned n=0;
   nir_foreach_instr_safe(i,part){
     if(!allowed79(i))continue;
     if(i->type==nir_instr_type_alu&&++n>((mode&16)?96:10))break;
     bool ok=nir_foreach_src(i,dominates79,b);
     if(!ok)continue;
     nir_instr_move(nir_after_block_before_jump(b),i);
     progress=true;
   }
  }
 }
 if(progress){nir_progress(true,f,nir_metadata_control_flow);nir_opt_cse(s);nir_opt_dce(s);}
 return progress;
}
static void gow79_late(nir_shader*s,unsigned mode){
 bool changed=false;
 if(mode&1)changed|=end79(s);
 if(mode&2)changed|=imply79(s);
 if(mode&4)changed|=move79(s,mode);
 if(mode&32){
  nir_opt_peephole_select_options o={(mode&64)?80u:12u,false,true,false};
  changed|=nir_opt_peephole_select(s,&o);
 }
 if(mode&256)changed|=nir_opt_if(s,nir_opt_if_optimize_phi_true_false);
 if(mode&512)changed|=nir_opt_move(s,nir_move_comparisons|nir_move_alu);
 if(mode&1024)changed|=nir_opt_sink(s,nir_move_const_undef|nir_move_comparisons|nir_move_alu);
 if(mode&2048)changed|=move79(s,mode);
 if(mode&128)changed|=mad79(s,1);
 if(changed){
   nir_opt_remove_phis(s);nir_opt_dce(s);nir_opt_cse(s);
   nir_shader_gather_info(s,nir_shader_get_entrypoint(s));nir_validate_shader(s,"late79");
 }
}
