#pragma once
#include "gow50.h"
namespace gow50 {
// Accept only a pure lookup waterfall. No barriers, texture operations,
// side effects, loop-carried indices or divergent early exits.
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
    auto *eq=op(a->condition.ssa,nir_op_ieq);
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
        if(alu->op==nir_op_ieq) {
            if(alu->src[0].src.ssa!=&read->def || !nir_src_is_const(alu->src[1].src))return nullptr;
            auto lit=nir_src_as_uint(alu->src[1].src);
            if(lit<=prev || lit>95)return nullptr;
            prev=lit;
            compares++;
        }else if(alu->op!=nir_op_bcsel)return nullptr;
    }
    if(compares!=79 && compares!=94)return nullptr;
    return read;
}
// Guard only a pure chain of equality tests. Keep the complete chain for
// negative, out-of-range or otherwise unexpected indices.
static bool singleUse50(nir_def *v) {unsigned count=0; nir_foreach_use_including_if(u,v) { (void)u; ++count; }return count==1;}
static void fast(nir_intrinsic_instr* read) {
    auto *head=read->instr.block;
    auto *branch=nir_if_first_then_block(nir_block_get_following_if(head));
    nir_instr *chain[192]{};
    unsigned count=0;
    nir_def *small=nullptr,*prev=nullptr,*test=nullptr;
    nir_foreach_instr(ins,branch) {
        if(ins->type==nir_instr_type_load_const) continue;
        auto *a=nir_instr_as_alu(ins);
        if(a->op==nir_op_ieq) {
            if(test || !op(&a->def,nir_op_ieq) || a->def.bit_size!=1)return;
            if(nir_src_as_uint(a->src[1].src)>=8 && !small)small=prev;
            test=&a->def;
        }else{
            if(!test || a->src[0].src.ssa!=test || !scalar(&a->def) ||
               (prev && a->src[2].src.ssa!=prev))return;
            if(prev && !singleUse50(prev))return;
            if(!singleUse50(test))return;
            prev=&a->def;
            test=nullptr;
        }
        if(small)chain[count++]=ins;
    }
    if(!small || !prev || test || !count || count>=192 || !singleUse50(prev))return;
    auto *after=nir_cf_node_as_block(nir_cf_node_next(&nir_block_get_following_if(head)->cf_node));
    nir_src *use=nullptr;
    nir_foreach_use(u,prev) {if(nir_src_use_instr(u)->block!=after)return; use=u;}
    if(!use)return;
    if(nir_def_used_by_if(prev))return;
    auto bb=nir_builder_at(nir_after_block(branch));
    nir_push_if(&bb,nir_uge_imm(&bb,&read->def,8));
    for(unsigned i=0;i<count;i++){
        nir_instr_move(bb.cursor,chain[i]);
        bb.cursor=nir_after_instr(chain[i]);
    }
    nir_push_else(&bb,nullptr);
    nir_pop_if(&bb,nullptr);
    auto* merged=nir_if_phi(&bb,prev,small);
    nir_src_rewrite(use,merged);
}
static unsigned selectors(nir_shader* s) {
    if(s->info.stage!=MESA_SHADER_COMPUTE || s->info.workgroup_size[0]!=64 ||
       s->info.workgroup_size[1]!=1 || s->info.workgroup_size[2]!=1)return 0;
    auto* impl=nir_shader_get_entrypoint(s);
    nir_metadata_require(impl,nir_metadata_dominance);
    unsigned n=0; nir_intrinsic_instr *reads[8]{};
    nir_foreach_block(h,impl) {
        auto* read=lookup(h,impl);
        if(!read)continue;
        if(n==8)return 0;
        reads[n++]=read;
    }
    for(unsigned j=0;j<n;j++) {
        auto *read=reads[j];
        auto* eq=nir_instr_as_alu(nir_instr_next(&read->instr));
        fast(read);
        auto builder=nir_builder_at(nir_before_instr(&read->instr));
        nir_def_replace(&eq->def,nir_imm_true(&builder));
        nir_def_replace(&read->def,read->src[0].ssa);
    }
    if(n) {
        nir_progress(true,impl,nir_metadata_none);
        for(unsigned i=0;i<5;i++) {
            bool progress=nir_opt_dead_cf(s);
            progress|=nir_opt_remove_phis(s);
            progress|=nir_opt_dce(s);
            if(!progress)break;
        }
    }
    return n;
}
}
