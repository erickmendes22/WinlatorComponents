// SPDX-License-Identifier: MIT
#pragma once
namespace imply66 {
static nir_alu_instr* op(nir_def*x,nir_op k){
 if(x->bit_size!=1||x->num_components!=1||nir_def_instr(x)->type!=nir_instr_type_alu)return nullptr;
 auto*a=nir_instr_as_alu(nir_def_instr(x));
 if(a->op!=k)return nullptr;
 for(unsigned j=0;j<nir_op_infos[k].num_inputs;j++)
   if(a->src[j].src.ssa->num_components!=1||a->src[j].swizzle[0])return nullptr;
 return a;
}
static bool run(nir_shader*s){
 if(s->info.stage!=MESA_SHADER_FRAGMENT||!s->info.fs.uses_discard||s->info.writes_memory)return false;
 auto*impl=nir_shader_get_entrypoint(s);
 unsigned changed=0;
 nir_foreach_block(join,impl){
  auto*prev=nir_cf_node_prev(&join->cf_node);
  if(!prev||prev->type!=nir_cf_node_if||nir_block_num_preds(join)!=2)continue;
  auto*br=nir_cf_node_as_if(prev);
  auto*y=nir_if_last_then_block(br),*n=nir_if_last_else_block(br);
  if(y->successors[0]!=join||n->successors[0]!=join||y->successors[1]||n->successors[1])continue;
  auto*next=nir_block_get_following_if(join);
  if(!next)continue;
  auto*not1=op(next->condition.ssa,nir_op_inot);if(!not1)continue;
  auto*both=op(not1->src[0].src.ssa,nir_op_iand);if(!both)continue;
  auto*partner=both->src[0].src.ssa==br->condition.ssa?both->src[1].src.ssa:
    both->src[1].src.ssa==br->condition.ssa?both->src[0].src.ssa:nullptr;
  if(!partner||nir_def_instr(partner)->type!=nir_instr_type_phi||nir_def_instr(partner)->block!=join)continue;
  auto*P=nir_instr_as_phi(nir_def_instr(partner));
  auto*ys=nir_phi_get_src_from_block(P,y);if(!ys)continue;
  nir_foreach_instr(i,join){
   if(i->type!=nir_instr_type_phi)break;
   auto*q=nir_instr_as_phi(i);if(q->def.bit_size!=1||q->def.num_components!=1)continue;
   auto*a=nir_phi_get_src_from_block(q,y),*b=nir_phi_get_src_from_block(q,n);
   if(!a||!b||!nir_src_is_const(b->src)||!nir_src_as_bool(b->src))continue;
   auto*inv=op(a->src.ssa,nir_op_inot);
   if(!inv||inv->src[0].src.ssa!=ys->src.ssa)continue;
   // phi(!x,true) == !(cond && phi(x,anything)).
   nir_def_rewrite_uses(&not1->def,&q->def);
   auto*t=nir_if_first_then_block(next);
   if(nir_block_num_preds(t)==1){
    nir_foreach_instr_safe(u,t){
     if(u->type!=nir_instr_type_alu)continue;
     auto*z=op(&nir_instr_as_alu(u)->def,nir_op_iand);if(!z)continue;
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
}
