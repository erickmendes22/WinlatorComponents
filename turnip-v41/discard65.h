// SPDX-License-Identifier: MIT
#pragma once
#include "nir/nir_builder.h"
namespace discard65 {
// Only combine demotes separated by constants or lane-local scalar ALU.
// Bound the distance to avoid delaying a kill across expensive work.
static bool run(nir_shader *s) {
 if(s->info.stage!=MESA_SHADER_FRAGMENT||!s->info.fs.uses_discard||
    s->info.fs.uses_fbfetch_output||s->info.writes_memory)return false;
 auto *impl=nir_shader_get_entrypoint(s);
 bool progress=false;
 nir_foreach_block(block,impl){
  nir_intrinsic_instr *prev=nullptr;
  unsigned gap=0;
  nir_def *seen[8]{};unsigned used=0;
  nir_foreach_instr_safe(ins,block){
   if(ins->type==nir_instr_type_load_const)continue;
   if(ins->type==nir_instr_type_alu && ++gap<=4 && nir_instr_can_speculate(ins))continue;
   if(ins->type!=nir_instr_type_intrinsic||nir_instr_as_intrinsic(ins)->intrinsic!=nir_intrinsic_demote_if){prev=nullptr;continue;}
   auto *i=nir_instr_as_intrinsic(ins);
   bool duplicate=false;
   for(unsigned j=0;j<used;++j)duplicate|=seen[j]==i->src[0].ssa;
   if(duplicate){
     nir_instr_remove(ins);progress=true;continue;
   }
   if(used<8)seen[used++]=i->src[0].ssa;
   if(prev && prev->src[0].ssa->bit_size==1 && i->src[0].ssa->bit_size==1) {
    auto b=nir_builder_at(nir_before_instr(ins));
    auto *cond=nir_ior(&b,prev->src[0].ssa,i->src[0].ssa);
    nir_src_rewrite(&i->src[0],cond);nir_instr_remove(&prev->instr);progress=true;
   }
   gap=0;prev=i;
  }
 }
 if(progress){nir_progress(true,impl,nir_metadata_control_flow);nir_opt_dce(s);}
 return progress;
}
}
