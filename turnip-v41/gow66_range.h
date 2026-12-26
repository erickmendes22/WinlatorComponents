// SPDX-License-Identifier: MIT
#pragma once
namespace range66 {
static bool is(nir_scalar x,nir_op op){
 return x.def && x.def->bit_size==32 && nir_scalar_is_alu(x)&&nir_scalar_alu_op(x)==op;
}
static nir_scalar src(nir_scalar x,unsigned i){return nir_scalar_chase_alu_src(x,i);}
static bool imm(nir_scalar x,uint32_t u){
 return x.def && x.def->bit_size==32&&nir_scalar_is_const(x)&&nir_scalar_as_uint(x)==u;
}
static nir_scalar other(nir_scalar x,nir_op op,uint32_t u){
 if(!is(x,op))return {};
 for(unsigned i=0;i<2;i++)if(imm(src(x,i),u))return src(x,1-i);
 return {};
}
// The upper branch lies in [0,0.99999], the lower branch is <=0.
// Multiplication by eight therefore truncates to 0..7. No FP edits.
static bool index7(nir_scalar x){
 if(!is(x,nir_op_f2i32))return false;
 auto m=other(src(x,0),nir_op_fmul,0x41000000);
 if(!is(m,nir_op_fmax))return false;
 for(unsigned j=0;j<2;j++){
  auto l=other(src(m,j),nir_op_fmin,0);
  auto h=other(other(src(m,1-j),nir_op_fmin,0x3f7fff58),nir_op_fmax,0);
  if(l.def&&h.def&&nir_scalar_equal(l,h))return true;
 }
 return false;
}
static bool small(nir_scalar x){
 if(x.def->bit_size!=32)return false;
 auto*r=nir_def_as_intrinsic_or_null(x.def);
 if(r&&r->intrinsic==nir_intrinsic_read_first_invocation&&r->def.num_components==1)
    x={r->src[0].ssa,0};
 if(index7(x))return true;
 if(!is(x,nir_op_iadd))return false;
 for(unsigned i=0;i<2;i++){
  auto a=src(x,i),b=src(x,1-i);
  if(!is(b,nir_op_b2i32)||!index7(a))continue;
  auto t=src(b,0);
  if(nir_scalar_is_alu(t)&&nir_scalar_alu_op(t)==nir_op_ilt&&
     nir_scalar_equal(src(t,0),a)&&imm(src(t,1),7))return true;
 }
 return false;
}
static nir_intrinsic_instr* lookup(nir_block* h,nir_function_impl* impl) {
    if(h->cf_node.parent->type!=nir_cf_node_loop) return nullptr;
    auto* loop=nir_cf_node_as_loop(h->cf_node.parent);
    if(nir_loop_first_block(loop)!=h || nir_loop_has_continue_construct(loop))return nullptr;
    auto *a=nir_block_get_following_if(h);
    if(!a || nir_if_first_then_block(a)!=nir_if_last_then_block(a) ||
       nir_if_first_else_block(a)!=nir_if_last_else_block(a) ||
       nir_block_first_instr(nir_if_first_else_block(a)))return nullptr;
    auto *mid=nir_cf_node_as_block(nir_cf_node_next(&a->cf_node));
    auto *b=nir_block_get_following_if(mid);
    if(!b || b->condition.ssa!=a->condition.ssa ||
       nir_if_first_then_block(b)!=nir_if_last_then_block(b) ||
       nir_if_first_else_block(b)!=nir_if_last_else_block(b) ||
       nir_block_first_instr(nir_if_first_else_block(b)) ||
       nir_cf_node_next(&b->cf_node)!=&nir_loop_last_block(loop)->cf_node ||
       nir_block_first_instr(nir_loop_last_block(loop)))return nullptr;
    auto *stop=nir_if_first_then_block(b);
    if(!nir_block_ends_in_jump(stop) || nir_block_first_instr(stop)!=nir_block_last_instr(stop) ||
       nir_instr_as_jump(nir_block_last_instr(stop))->type!=nir_jump_break)return nullptr;
    auto *eq=gow50::op(a->condition.ssa,nir_op_ieq);
    if(!eq)return nullptr;
    auto *first=nir_def_instr(eq->src[0].src.ssa);
    if(first->type!=nir_instr_type_intrinsic || first->block!=h)return nullptr;
    auto *read=nir_instr_as_intrinsic(first);
    auto *idx=eq->src[1].src.ssa;
    if(read->intrinsic!=nir_intrinsic_read_first_invocation || read->src[0].ssa!=idx ||
       !nir_block_dominates(nir_def_instr(idx)->block,nir_cf_node_as_block(nir_cf_node_prev(&loop->cf_node))))return nullptr;
    auto *entry=nir_block_first_instr(h);
    auto *result=nir_block_first_instr(mid);
    if(!entry || entry->type!=nir_instr_type_phi || nir_instr_next(entry)!=first ||
       nir_instr_next(first)!=&eq->instr || nir_instr_next(&eq->instr) ||
       !result || result->type!=nir_instr_type_phi || nir_instr_next(result)) return nullptr;
    auto *value=&nir_instr_as_phi(entry)->def;
    auto *branch=nir_if_first_then_block(a);
    auto *carry=nir_phi_get_src_from_block(nir_instr_as_phi(entry),nir_loop_last_block(loop));
    auto *pass=nir_phi_get_src_from_block(nir_instr_as_phi(result),nir_if_first_else_block(a));
    if(!carry || !pass || carry->src.ssa!=&nir_instr_as_phi(result)->def || pass->src.ssa!=value)return nullptr;
    nir_foreach_use(u,value) if(nir_src_use_instr(u)!=result && nir_src_use_instr(u)->block!=branch)return nullptr;
    nir_foreach_if_use(u,value) return nullptr;
    nir_foreach_use(u,&read->def) if(nir_src_use_instr(u)!=&eq->instr && nir_src_use_instr(u)->block!=branch)return nullptr;
    nir_foreach_if_use(u,&read->def) return nullptr;
    unsigned compares=0,prev=0;
    nir_foreach_instr(ins,branch) {
        if(ins->type==nir_instr_type_load_const)continue;
        if(ins->type!=nir_instr_type_alu)return nullptr;
        auto* alu=nir_instr_as_alu(ins);
        if(alu->def.num_components!=1)return nullptr;
        if(alu->op==nir_op_ieq) {
            if(alu->src[0].src.ssa!=&read->def || !nir_src_is_const(alu->src[1].src))return nullptr;
            auto lit=nir_src_as_uint(alu->src[1].src);
            if((compares && lit<=prev) || lit>95)return nullptr;
            prev=lit;
            compares++;
        }else if(alu->op!=nir_op_bcsel && alu->op!=nir_op_ior)return nullptr;
    }
    if(compares<4||!small({idx,0})||idx->num_components!=1)return nullptr;
    nir_foreach_use(u,&eq->def) return nullptr;
    if(read->def.num_components!=1 || read->def.bit_size!=32)return nullptr;
    return read;
}
static unsigned waterfall(nir_shader*s){
 auto*impl=nir_shader_get_entrypoint(s);
 nir_metadata_require(impl,nir_metadata_dominance);
 unsigned n=0;
 nir_foreach_block(h,impl){
  auto*read=lookup(h,impl);if(!read)continue;
  auto*eq=nir_instr_as_alu(nir_instr_next(&read->instr));
  auto b=nir_builder_at(nir_before_instr(&read->instr));
  nir_def_replace(&eq->def,nir_imm_true(&b));
  nir_def_replace(&read->def,read->src[0].ssa);
  ++n;
 }
 if(n)nir_progress(true,impl,nir_metadata_control_flow);
 return n;
}
static unsigned run(nir_shader*s){
 auto*impl=nir_shader_get_entrypoint(s);unsigned hits=waterfall(s);
 nir_foreach_block(b,impl)nir_foreach_instr_safe(i,b){
  if(i->type!=nir_instr_type_alu)continue;
  auto*a=nir_instr_as_alu(i);
  if(a->def.num_components!=1||a->def.bit_size!=1||
     (a->op!=nir_op_ieq&&a->op!=nir_op_uge&&a->op!=nir_op_ult&&a->op!=nir_op_ine))continue;
  nir_scalar t={&a->def,0};
  for(unsigned j=0;j<2;j++){
   auto k=src(t,j);
   if(!nir_scalar_is_const(k)||k.def->bit_size!=32||nir_scalar_as_uint(k)<8||!small(src(t,1-j)))continue;
   bool v=a->op==nir_op_ine||(a->op==nir_op_uge&&!j)||(a->op==nir_op_ult&&j);
   auto build=nir_builder_at(nir_before_instr(i));
   nir_def_replace(&a->def,nir_imm_bool(&build,v));hits++;break;
  }
 }
 if(hits){
  nir_progress(true,impl,nir_metadata_control_flow);
  for(unsigned i=0;i<4;i++){
   nir_opt_constant_folding(s);nir_opt_copy_prop(s);nir_opt_dead_cf(s);
   nir_opt_remove_phis(s);nir_opt_dce(s);
  }
  nir_shader_gather_info(s,impl);
  nir_validate_shader(s,"GOW66 proven selector bounds");
 }
 return hits;
}
}
