// SPDX-License-Identifier: MIT
#pragma once
#include "gow50.h"
namespace gow50 {
// Retain only the source selection within the same four invocations.
static unsigned quads(nir_shader *s) {
    if(s->info.stage!=MESA_SHADER_FRAGMENT || s->info.fs.uses_fbfetch_output ||
       s->info.fs.color_is_dual_source)return 0;
    auto *impl=nir_shader_get_entrypoint(s);
    unsigned color=0,count=0;
    nir_foreach_block(b,impl) {
        nir_foreach_instr(ins,b) {
            if(ins->type!=nir_instr_type_intrinsic)continue;
            auto *i=nir_instr_as_intrinsic(ins);
            if(i->intrinsic!=nir_intrinsic_store_output)continue;
            const auto loc=nir_intrinsic_io_semantics(i).location;
            if(loc<FRAG_RESULT_DATA0 || loc>FRAG_RESULT_DATA4 ||
               !nir_src_is_const(i->src[1]) || nir_src_as_uint(i->src[1])!=0 ||
               nir_intrinsic_write_mask(i)!=(loc==FRAG_RESULT_DATA4?3u:15u))return 0;
            color|=1u<<(loc-FRAG_RESULT_DATA0);
        }
    }
    if(color!=31)return 0;
    nir_foreach_block(b,impl) {
        nir_foreach_instr_safe(ins,b) {
            if(ins->type!=nir_instr_type_intrinsic)continue;
            auto *i=nir_instr_as_intrinsic(ins);
            if(i->intrinsic!=nir_intrinsic_shuffle || !scalar(&i->def) || !scalar(i->src[0].ssa))continue;
            auto *combine=op(i->src[1].ssa,nir_op_ior);
            if(!combine)continue;
            auto *hi=op(combine->src[0].src.ssa,nir_op_iand);
            auto *lo=op(combine->src[1].src.ssa,nir_op_iand);
            if(!hi || !lo || !imm(hi->src[1].src.ssa,~3u) || !imm(lo->src[1].src.ssa,3))continue;
            auto *lane=hi->src[0].src.ssa;
            auto *li=nir_def_instr(lane);
            if(li->type!=nir_instr_type_intrinsic ||
               nir_instr_as_intrinsic(li)->intrinsic!=nir_intrinsic_load_subgroup_invocation)continue;
            auto *pick=op(lo->src[0].src.ssa,nir_op_ushr);
            if(!pick || !nir_src_is_const(pick->src[0].src))continue;
            auto *shift=op(pick->src[1].src.ssa,nir_op_ishl);
            if(!shift || !imm(shift->src[1].src.ssa,1))continue;
            auto *low=op(shift->src[0].src.ssa,nir_op_iand);
            if(!low || low->src[0].src.ssa!=lane || !imm(low->src[1].src.ssa,3))continue;
            const auto table=nir_src_as_uint(pick->src[0].src);
            if(table!=0xf5 && table!=0xa0 && table!=0xee && table!=0x44)continue;
            const unsigned bit=(table==0xf5 || table==0xa0)?1:2;
            const unsigned side=(table==0xf5 || table==0xee)?bit:0;
            auto builder=nir_builder_at(nir_before_instr(ins));
            auto *p=&builder;
            auto *test=nir_ieq_imm(p,nir_iand_imm(p,lane,bit),side);
            auto *x=i->src[0].ssa;
            auto *other=nir_shuffle_xor(p,x,nir_imm_int(p,bit));
            nir_def_replace(&i->def,nir_bcsel(p,test,x,other));
            ++count;
        }
    }
    if(count){
        nir_progress(true,impl,nir_metadata_control_flow);
        nir_opt_cse(s);
        nir_opt_dce(s);
    }
    return count;
}
}
