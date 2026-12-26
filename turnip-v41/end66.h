// SPDX-License-Identifier: MIT
#pragma once
namespace end66 {
static bool run(nir_shader*s){
 if(s->info.stage!=MESA_SHADER_FRAGMENT||!s->info.fs.uses_discard||
   s->info.outputs_written||s->info.writes_memory||s->info.fs.uses_fbfetch_output)return false;
 auto*impl=nir_shader_get_entrypoint(s);
 auto*join=nir_impl_last_block(impl);
 auto*prev=nir_cf_node_prev(&join->cf_node);
 if(!prev||prev->type!=nir_cf_node_if||nir_block_num_preds(join)!=2)return false;
 auto*br=nir_cf_node_as_if(prev);
 auto*y=nir_if_last_then_block(br),*n=nir_if_last_else_block(br);
 if(y->successors[0]!=join||n->successors[0]!=join||y->successors[1]||n->successors[1]||
    nir_block_ends_in_jump(y)||nir_block_ends_in_jump(n))return false;
 auto*i=nir_block_last_instr(join);if(!i||i->type!=nir_instr_type_intrinsic)return false;
 auto*d=nir_instr_as_intrinsic(i);if(d->intrinsic!=nir_intrinsic_demote_if)return false;
 auto*inv=imply66::op(d->src[0].ssa,nir_op_inot);
 auto*src=inv?inv->src[0].src.ssa:d->src[0].ssa;
 auto*m=nir_def_instr(src);
 if(m->type!=nir_instr_type_phi||m->block!=join||src->bit_size!=1||src->num_components!=1)return false;
 nir_foreach_instr(u,join)if(u!=i&&u->type!=nir_instr_type_phi&&(!inv||u!=&inv->instr))return false;
 auto*phi=nir_instr_as_phi(m);
 auto*ya=nir_phi_get_src_from_block(phi,y),*na=nir_phi_get_src_from_block(phi,n);
 if(!ya||!na||!nir_src_is_const(na->src))return false;
 for(auto*b:{y,n}){
  auto*value=nir_phi_get_src_from_block(phi,b)->src.ssa;
  auto build=nir_builder_at(nir_after_block(b));
  nir_demote_if(&build,inv?nir_inot(&build,value):value);
 }
 nir_instr_remove(i);nir_progress(true,impl,nir_metadata_control_flow);
 nir_opt_dce(s);nir_opt_constant_folding(s);nir_opt_algebraic(s);nir_opt_dce(s);
 nir_shader_gather_info(s,impl);nir_validate_shader(s,"terminal demote");
 return true;
}
}
