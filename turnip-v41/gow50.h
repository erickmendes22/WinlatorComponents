// SPDX-License-Identifier: MIT
#pragma once
#include "nir/nir_builder.h"
namespace gow50 {
static bool scalar(nir_def* x) {return x && x->bit_size==32 && x->num_components==1;}
static bool imm(nir_def* x, unsigned n) {
    return scalar(x) && nir_def_instr(x)->type==nir_instr_type_load_const &&
           nir_instr_as_load_const(nir_def_instr(x))->value[0].u32==n;
}
static nir_alu_instr* op(nir_def* x,nir_op expected) {
    if (!x || x->num_components!=1 || nir_def_instr(x)->type!=nir_instr_type_alu) return nullptr;
    auto *a=nir_instr_as_alu(nir_def_instr(x));
    if (a->op!=expected) return nullptr;
    for (unsigned i=0;i<nir_op_infos[expected].num_inputs;i++)
        if (!scalar(a->src[i].src.ssa) || a->src[i].swizzle[0]) return nullptr;
    return a;
}
static bool phi(nir_def* x,nir_block* head,nir_block* tail,nir_def*& start,nir_def*& step) {
    if (!scalar(x) || nir_def_instr(x)->type!=nir_instr_type_phi || nir_def_instr(x)->block!=head) return false;
    unsigned n=0;
    nir_foreach_phi_src(s,nir_instr_as_phi(nir_def_instr(x))) {
        if(s->pred==tail) step=s->src.ssa;
        else start=s->src.ssa;
        n++;
    }
    return n==2 && start && step;
}
static bool mask12(nir_def* x) {
    auto* a=op(x,nir_op_iand);
    return a && (imm(a->src[1].src.ssa,4095) || imm(a->src[0].src.ssa,4095));
}
// Require the only back edge to increment a zero-initialized scalar by one.
// Each iteration either removes the lowest set bit, or compares to popcount.
static bool bounded(nir_def* counter,nir_block* body) {
    if(!scalar(counter)) return false;
    auto* head=nir_def_instr(counter)->block;
    if(!head || head->cf_node.parent->type!=nir_cf_node_loop) return false;
    auto *loop=nir_cf_node_as_loop(head->cf_node.parent);
    if(nir_loop_first_block(loop)!=head || nir_loop_has_continue_construct(loop) ||
       body->cf_node.parent!=head->cf_node.parent || body==head) return false;
    auto *tail=nir_loop_last_block(loop);
    nir_def *init=nullptr,*step=nullptr;
    if(!phi(counter,head,tail,init,step) || !imm(init,0))return false;
    auto* inc=op(step,nir_op_iadd);
    if(!inc || inc->src[0].src.ssa!=counter || !imm(inc->src[1].src.ssa,1))return false;
    auto *test=nir_block_get_following_if(head);
    if(!test) return false;
    auto *stop=nir_if_first_then_block(test);
    if(!nir_block_ends_in_jump(stop) || nir_instr_as_jump(nir_block_last_instr(stop))->type!=nir_jump_break)return false;
    auto *cond=test->condition.ssa;
    if(auto* ge=op(cond,nir_op_ige)){
        auto *pop=op(ge->src[1].src.ssa,nir_op_bit_count);
        return ge->src[0].src.ssa==counter && pop && mask12(pop->src[0].src.ssa);
    }
    auto *eq=op(cond,nir_op_ieq);
    if(!eq || !imm(eq->src[0].src.ssa,~0u))return false;
    auto *pos=op(eq->src[1].src.ssa,nir_op_ufind_msb_rev);
    auto *rev=pos?op(pos->src[0].src.ssa,nir_op_bitfield_reverse):nullptr;
    if(!rev)return false;
    auto *m=rev->src[0].src.ssa;
    nir_def *seed=nullptr,*next=nullptr;
    if(!phi(m,head,tail,seed,next) || !mask12(seed))return false;
    auto *clear=op(next,nir_op_iand);
    if(!clear || clear->src[0].src.ssa!=m)return false;
    auto *inv=op(clear->src[1].src.ssa,nir_op_inot);
    auto *sh=inv?op(inv->src[0].src.ssa,nir_op_ishl):nullptr;
    return sh && imm(sh->src[0].src.ssa,1) && sh->src[1].src.ssa==&pos->def;
}
static unsigned prune(nir_shader* s) {
    if(s->info.stage!=MESA_SHADER_COMPUTE || s->info.workgroup_size_variable ||
       s->info.workgroup_size[0]!=64 || s->info.workgroup_size[1]!=1 || s->info.workgroup_size[2]!=1)return 0;
    auto* impl=nir_shader_get_entrypoint(s);
    unsigned changed=0;
    nir_foreach_block(b,impl){
        nir_foreach_instr_safe(ins,b){
            if(ins->type!=nir_instr_type_alu) continue;
            auto* a=op(&nir_instr_as_alu(ins)->def,nir_op_ieq);
            if(!a || a->def.bit_size!=1 || !nir_src_is_const(a->src[1].src) ||
               nir_src_as_uint(a->src[1].src)<12 || !bounded(a->src[0].src.ssa,b))continue;
            auto builder=nir_builder_at(nir_before_instr(ins));
            nir_def_replace(&a->def,nir_imm_false(&builder));
            changed++;
        }
    }
    if(changed){
        nir_progress(true,impl,nir_metadata_control_flow);
        for(int i=0;i<6;i++){
            bool p=nir_opt_constant_folding(s);
            p|=nir_opt_remove_phis(s);
            p|=nir_opt_dce(s);
            if(!p)break;
        }
    }
    return changed;
}
}
