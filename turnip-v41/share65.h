// SPDX-License-Identifier: MIT
#pragma once
#include "nir/nir_builder.h"
namespace share65 {
// Require a 64 x 1 x 1 group. Recognize only exact byte offset 4 * local_id.x.
// Distinct base offsets are disjoint 256-byte planes.
static bool private_index(nir_def*d){
 if(d->bit_size!=32||d->num_components!=1)return false;
 auto s=nir_scalar_resolved(d,0);
 if(!nir_scalar_is_alu(s)||nir_scalar_alu_op(s)!=nir_op_ishl)return false;
 auto amount=nir_scalar_chase_alu_src(s,1);
 if(!nir_scalar_is_const(amount)||nir_scalar_as_uint(amount)!=2)return false;
 auto idx=nir_scalar_chase_alu_src(s,0);
 if(nir_scalar_is_alu(idx)&&nir_scalar_alu_op(idx)==nir_op_iand){
   auto mask=nir_scalar_chase_alu_src(idx,1);
   if(!nir_scalar_is_const(mask)||nir_scalar_as_uint(mask)!=63)return false;
   idx=nir_scalar_chase_alu_src(idx,0);
 }
 auto *i=nir_def_as_intrinsic_or_null(idx.def);
 return i&&idx.comp==0&&(i->intrinsic==nir_intrinsic_load_local_invocation_id||
                           i->intrinsic==nir_intrinsic_load_local_invocation_index);
}
static bool run(nir_shader*s){
 if(s->info.stage!=MESA_SHADER_COMPUTE||s->info.workgroup_size_variable||
    s->info.workgroup_size[0]!=64||s->info.workgroup_size[1]!=1||s->info.workgroup_size[2]!=1||
    s->info.shared_size<256||s->info.shared_size>4096)return false;
 auto *impl=nir_shader_get_entrypoint(s);
 nir_block*block=nullptr;
 nir_intrinsic_instr *access[64]{};
 unsigned n=0,available=0,loads=0;
 nir_foreach_block(b,impl){
  nir_foreach_instr(ins,b){
   if(ins->type==nir_instr_type_call||ins->type==nir_instr_type_deref)return false;
   if(ins->type!=nir_instr_type_intrinsic)continue;
   auto *i=nir_instr_as_intrinsic(ins);
   switch(i->intrinsic){
    case nir_intrinsic_load_local_invocation_id:
    case nir_intrinsic_load_local_invocation_index:
    case nir_intrinsic_load_subgroup_invocation:
    case nir_intrinsic_load_subgroup_lt_mask:
    case nir_intrinsic_load_workgroup_id:
    case nir_intrinsic_load_base_workgroup_id:
    case nir_intrinsic_bindless_resource_ir3:
    case nir_intrinsic_load_push_constant:
    case nir_intrinsic_load_ubo:
    case nir_intrinsic_load_ssbo:
    case nir_intrinsic_store_ssbo:
    case nir_intrinsic_bindless_image_store:
    case nir_intrinsic_barrier:continue;
    case nir_intrinsic_load_shared:
    case nir_intrinsic_store_shared:break;
    default:return false;
   }
   if((block&&block!=b)||n>=64||i->num_components!=1||nir_intrinsic_access(i))return false;
   block=b;
   unsigned base=nir_intrinsic_base(i);
   bool st=i->intrinsic==nir_intrinsic_store_shared;
   if(base>s->info.shared_size-256||base%256||!private_index(i->src[st?1:0].ssa))return false;
   unsigned plane=base/256;
   if(st){
    if(i->src[0].ssa->bit_size!=32||nir_intrinsic_write_mask(i)!=1)return false;
    available|=1u<<plane;
   } else {
    if(i->def.bit_size!=32||!(available&(1u<<plane)))return false;
    ++loads;
   }
   access[n++]=i;
  }
 }
 if(!loads)return false;
 nir_def *value[16]{};
 for(unsigned k=0;k<n;k++){
  auto *i=access[k];auto &v=value[nir_intrinsic_base(i)/256];
  if(i->intrinsic==nir_intrinsic_store_shared){
   v=i->src[0].ssa;nir_instr_remove(&i->instr);
  }else nir_def_replace(&i->def,v);
 }
 nir_progress(true,impl,nir_metadata_control_flow);
 nir_opt_dce(s);nir_shader_gather_info(s,impl);
 return true;
}
}

namespace share65 {
// Invoked exclusively after forwarding every access to the shared planes.
// Keep the control dependency. Never touch mixed-domain barriers.
static void vacant(nir_shader *s){
 auto *impl=nir_shader_get_entrypoint(s);
 nir_foreach_function_impl(other,s)if(other!=impl)return;
 nir_foreach_block(b,impl){
  nir_foreach_instr(ins,b){
   if(ins->type!=nir_instr_type_intrinsic)continue;
   auto *i=nir_instr_as_intrinsic(ins);
   if(i->intrinsic==nir_intrinsic_load_shared||i->intrinsic==nir_intrinsic_store_shared)return;
  }
 }
 nir_foreach_block(b,impl){
  nir_foreach_instr(ins,b){
   if(ins->type!=nir_instr_type_intrinsic)continue;
   auto *i=nir_instr_as_intrinsic(ins);
   if(i->intrinsic!=nir_intrinsic_barrier||
      nir_intrinsic_execution_scope(i)!=SCOPE_WORKGROUP||
      nir_intrinsic_memory_scope(i)!=SCOPE_WORKGROUP||
      nir_intrinsic_memory_modes(i)!=nir_var_mem_shared||
      nir_intrinsic_memory_semantics(i)!=NIR_MEMORY_ACQ_REL)continue;
   nir_intrinsic_set_memory_modes(i,(nir_variable_mode)0);
   nir_intrinsic_set_memory_scope(i,SCOPE_NONE);
   nir_intrinsic_set_memory_semantics(i,(nir_memory_semantics)0);
  }
 }
 s->info.shared_size=0;
 nir_progress(true,impl,nir_metadata_control_flow);
 nir_shader_gather_info(s,impl);
}
}
