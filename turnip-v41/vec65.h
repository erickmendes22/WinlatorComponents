// SPDX-License-Identifier: MIT
#pragma once
#include "nir/nir_builder.h"
namespace vec65 {
static bool combine(unsigned align,unsigned off,unsigned bits,unsigned n,int64_t gap,nir_intrinsic_instr *a,nir_intrinsic_instr*b,void*){
 if(bits!=32||align<16||(off&3)||(off&15)+4*n>16||n<3||n>4||(gap!=4&&gap!=8))return false;
 if(a->intrinsic!=nir_intrinsic_load_ssbo||b->intrinsic!=nir_intrinsic_load_ssbo||
    a->def.bit_size!=32||b->def.bit_size!=32||a->def.num_components+b->def.num_components+gap/4!=n)return false;
 unsigned access=nir_intrinsic_access(a),need=ACCESS_NON_WRITEABLE|ACCESS_CAN_REORDER;
 return access==nir_intrinsic_access(b)&&(access&need)==need&&!(access&(ACCESS_COHERENT|ACCESS_VOLATILE|ACCESS_ATOMIC));
}
static bool run(nir_shader*s,ir3_compiler*c){
 if(c->gen!=8||!c->has_isam_ssbo||!c->info->props.has_isam_v)return false;
 nir_load_store_vectorize_options v={};
 v.modes=v.robust_modes=nir_var_mem_ssbo;
 v.callback=combine;
 if(!nir_opt_load_store_vectorize(s,&v))return false;
 nir_opt_copy_prop(s);nir_opt_dce(s);nir_opt_cse(s);
 return true;
}
}
