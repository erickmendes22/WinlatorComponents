// SPDX-License-Identifier: MIT
#pragma once
#include "nir/nir_builder.h"
namespace cross65 {
// Cross-lane loads are only valid for an entire, linearly mapped wave.
// Return zero if this is not a provably in-plane nontrivial XOR.
static unsigned neighbor(nir_def *d){
 if(d->bit_size!=32||d->num_components!=1)return 0;
 auto x=nir_scalar_resolved(d,0);
 if(!nir_scalar_is_alu(x)||nir_scalar_alu_op(x)!=nir_op_ixor)return 0;
 auto lane=nir_scalar_chase_alu_src(x,0), bits=nir_scalar_chase_alu_src(x,1);
 if(lane.comp||!share65::private_index(lane.def)||!nir_scalar_is_const(bits))return 0;
 unsigned m=nir_scalar_as_uint(bits);
 return m<=252 && !(m&3)?m/4:0;
}
static bool run(nir_shader*s,const ir3_shader_options &o,ir3_compiler*c){
 if(o.api_wavesize!=IR3_SINGLE_ONLY||o.real_wavesize!=IR3_SINGLE_ONLY||
    c->gen!=8||c->info->threadsize_base!=64||s->info.derivative_group!=DERIVATIVE_GROUP_NONE)return false;
 if(s->info.stage!=MESA_SHADER_COMPUTE||s->info.workgroup_size_variable||
    s->info.workgroup_size[0]!=64||s->info.workgroup_size[1]!=1||s->info.workgroup_size[2]!=1||
    s->info.shared_size<256||s->info.shared_size>4096)return false;
 auto *impl=nir_shader_get_entrypoint(s);

 nir_intrinsic_instr *access[64]{};
 unsigned n=0,available=0,loads=0,ready=0;
 // All shared operations must occur in unconditional top-level blocks.
 // Exclude all jumps to prevent early exits or unstructured control.
 nir_foreach_function_impl(other,s)if(other!=impl)return false;
 nir_foreach_block(b,impl){
  nir_foreach_instr(ins,b){
   if(ins->type==nir_instr_type_jump||ins->type==nir_instr_type_call||ins->type==nir_instr_type_deref)return false;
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
    continue;
    case nir_intrinsic_barrier:
     if(b->cf_node.parent->type==nir_cf_node_function && nir_intrinsic_execution_scope(i)==SCOPE_WORKGROUP &&
        nir_intrinsic_memory_scope(i)==SCOPE_WORKGROUP &&
        (nir_intrinsic_memory_semantics(i)&NIR_MEMORY_ACQ_REL)==NIR_MEMORY_ACQ_REL &&
        (nir_intrinsic_memory_modes(i)&nir_var_mem_shared))ready=available;
     continue;
    case nir_intrinsic_load_shared:
    case nir_intrinsic_store_shared:break;
    default:return false;
   }
   if(b->cf_node.parent->type!=nir_cf_node_function||n>=64||i->num_components!=1||nir_intrinsic_access(i))return false;

   unsigned base=nir_intrinsic_base(i);
   bool st=i->intrinsic==nir_intrinsic_store_shared;
   if(base>s->info.shared_size-256||base%256)return false;
   unsigned plane=base/256;
   if(st){
    if(!share65::private_index(i->src[1].ssa)||(available&(1u<<plane))||i->src[0].ssa->bit_size!=32||nir_intrinsic_write_mask(i)!=1)return false;
    available|=1u<<plane;
   } else {
    if(i->def.bit_size!=32||!(ready&(1u<<plane))||!neighbor(i->src[0].ssa))return false;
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
  }else {
    auto b=nir_builder_at(nir_before_instr(&i->instr));
    unsigned mask=neighbor(i->src[0].ssa);
    nir_def_replace(&i->def,nir_shuffle_xor(&b,v,nir_imm_int(&b,mask)));
   }
 }
 nir_progress(true,impl,nir_metadata_control_flow);
 nir_opt_dce(s);nir_shader_gather_info(s,impl);
 return true;
}
}
