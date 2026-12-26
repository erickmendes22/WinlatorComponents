// SPDX-License-Identifier: MIT
#pragma once
namespace mux {
static nir_alu_instr* scalar(nir_def *d,nir_op op) {
 if(d->num_components!=1 || nir_def_instr(d)->type!=nir_instr_type_alu)return nullptr;
 auto *a=nir_instr_as_alu(nir_def_instr(d));
 if(a->op!=op)return nullptr;
 for(unsigned k=0;k<nir_op_infos[op].num_inputs;k++)
   if(a->src[k].src.ssa->num_components!=1 || a->src[k].swizzle[0])return nullptr;
 return a;
}
static bool chain(nir_alu_instr *root,unsigned chunk) {
 if(root->op!=nir_op_bcsel || root->def.bit_size!=32)return false;
 nir_def *values[128],*idx=nullptr,*tail=&root->def;
 unsigned n=0,first=0;
 while(n<128){
    auto *a=scalar(tail,nir_op_bcsel);
    if(!a || a->instr.block!=root->instr.block)break;
    auto *eq=scalar(a->src[0].src.ssa,nir_op_ieq);
    if(!eq || !nir_src_is_const(eq->src[1].src))break;
    auto *d=eq->src[0].src.ssa;
    if(d->bit_size!=32 || (idx && idx!=d))break;
    unsigned u=nir_src_as_uint(eq->src[1].src);
    if(n && u+1!=first)break;
    first=u; idx=d;values[n++]=a->src[1].src.ssa;
    tail=a->src[2].src.ssa;
 }
 if(n<16)return false;
 auto b=nir_builder_at(nir_before_instr(&root->instr));
 auto *offset=nir_iadd_imm(&b,idx,-int64_t(first));
 nir_def *bits[7]={},*result=tail;
 for(unsigned start=0;start<n;start+=chunk){
    unsigned size=n-start<chunk?n-start:chunk;
    nir_def *tmp[128];
    for(unsigned j=0;j<size;j++)tmp[j]=values[n-1-start-j];
    for(unsigned shift=0;size>1;++shift){
       if(!bits[shift])bits[shift]=nir_ine_imm(&b,nir_iand_imm(&b,offset,1u<<shift),0);
       unsigned out=0;
       for(unsigned j=0;j<size;j+=2)
          tmp[out++]=j+1<size?nir_bcsel(&b,bits[shift],tmp[j+1],tmp[j]):tmp[j];
       size=out;
    }
    auto *within=nir_ult_imm(&b,nir_iadd_imm(&b,offset,-int64_t(start)),n-start<chunk?n-start:chunk);
    result=nir_bcsel(&b,within,tmp[0],result);
 }
 nir_def_rewrite_uses(&root->def,result);
 return true;
}
static bool eligible(nir_shader *s) {
 unsigned count=0;
 nir_foreach_block(block,nir_shader_get_entrypoint(s)){
   nir_foreach_instr(i,block) {
      if(i->type==nir_instr_type_alu && nir_instr_as_alu(i)->op==nir_op_ieq &&
         ++count>=16)return true;
   }
 }
 return false;
}
static bool run(nir_shader *s,unsigned chunk=128){
 if(s->info.stage!=MESA_SHADER_COMPUTE || !chunk || chunk>128 || (chunk&(chunk-1)) || !eligible(s))return false;
 auto *impl=nir_shader_get_entrypoint(s);
 bool changed=false;
 unsigned folds=0;
 nir_foreach_block(block,impl){
   nir_foreach_instr_reverse_safe(i,block){
      if(i->type!=nir_instr_type_alu)continue;
      auto *alu=nir_instr_as_alu(i);
      if(alu->op!=nir_op_bcsel || folds>=8)continue;
      bool middle=false;
      nir_foreach_use(u,&alu->def){
         auto *next=nir_src_use_instr(u);
         if(next->type==nir_instr_type_alu && nir_instr_as_alu(next)->op==nir_op_bcsel &&
            u==&nir_instr_as_alu(next)->src[2].src)middle=true;
      }
      if(!middle && chain(alu,chunk)){changed=true;++folds;}
   }
 }
 if(changed){
    nir_progress(true,impl,nir_metadata_control_flow);
    nir_opt_dce(s);nir_opt_constant_folding(s);nir_opt_cse(s);nir_opt_dce(s);
    nir_validate_shader(s,"CS lookup");
 }
 return changed;
}
}
