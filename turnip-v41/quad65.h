// SPDX-License-Identifier: MIT
#pragma once
#include "gow50.h"
namespace gow65q {
using namespace gow50;
static nir_def* unmask(nir_def *d,unsigned m) {
 auto *a=op(d,nir_op_iand);
 if(!a)return nullptr;
 for(unsigned i=0;i<2;i++)if(imm(a->src[i].src.ssa,m))return a->src[1-i].src.ssa;
 return nullptr;
}
static bool replace(nir_builder *b,nir_intrinsic_instr *i,void*) {
 if(i->intrinsic!=nir_intrinsic_shuffle || !scalar(&i->def)|| !scalar(i->src[0].ssa))return false;
 auto *a=op(i->src[1].ssa,nir_op_ior);
 if(!a)return false;
 auto *lane=unmask(a->src[0].src.ssa,~3u);
 auto *lo=a->src[1].src.ssa;
 if(!lane){lane=unmask(lo,~3u);lo=a->src[0].src.ssa;}
 if(!lane || nir_def_instr(lane)->type!=nir_instr_type_intrinsic ||
    nir_instr_as_intrinsic(nir_def_instr(lane))->intrinsic!=nir_intrinsic_load_subgroup_invocation)return false;
 auto *ext=op(lo,nir_op_ubfe);
 if(ext && !imm(ext->src[2].src.ssa,2))return false;
 if(!ext){auto *q=unmask(lo,3);if(!q)return false;ext=op(q,nir_op_ushr);}
 if(!ext||!nir_src_is_const(ext->src[0].src))return false;
 auto *sh=op(ext->src[1].src.ssa,nir_op_ishl);
 if(!sh||!imm(sh->src[1].src.ssa,1)||unmask(sh->src[0].src.ssa,3)!=lane)return false;
 unsigned table=nir_src_as_uint(ext->src[0].src);
 b->cursor=nir_before_instr(&i->instr);
 auto *x=i->src[0].ssa;
 nir_def *values[4]={x},*out[4];
 for(unsigned j=0;j<4;j++){
   unsigned d=((table>>(2*j))&3)^j;
   if(!values[d])values[d]=nir_shuffle_xor(b,x,nir_imm_int(b,d));
   out[j]=values[d];
 }
 for(unsigned step=1;step<=2;step*=2){
   auto *test=nir_ieq_imm(b,nir_iand_imm(b,lane,step),0);
   for(unsigned j=0;j<4;j+=step*2)
    if(out[j]!=out[j+step])out[j]=nir_bcsel(b,test,out[j],out[j+step]);
 }
 nir_def_replace(&i->def,out[0]);return true;
}
static bool run(nir_shader *s){
 if(s->info.stage!=MESA_SHADER_FRAGMENT)return false;
 if(!nir_shader_intrinsics_pass(s,replace,nir_metadata_control_flow,nullptr))return false;
 nir_opt_cse(s);nir_opt_dce(s);return true;
}
}
