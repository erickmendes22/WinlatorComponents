// SPDX-License-Identifier: MIT
#pragma once
#include <atomic>
#include <map>
#include <set>
#include <functional>
extern "C" void tu_gow83_lower(nir_shader *, unsigned);

namespace gow83 {
namespace window {
static bool eligible82(nir_instr*i,bool tex){
 if(i->type==nir_instr_type_tex){
  auto*t=nir_instr_as_tex(i);
  return tex&&!t->is_sparse&&(t->op==nir_texop_txf||t->op==nir_texop_txl);
 }
 if(i->type!=nir_instr_type_intrinsic)return false;
 auto*a=nir_instr_as_intrinsic(i);
 if(a->intrinsic!=nir_intrinsic_load_ssbo_ir3)return false;
 auto x=nir_intrinsic_access(a);
 return (x&ACCESS_CAN_SPECULATE)&&(x&ACCESS_NON_WRITEABLE)&&(x&ACCESS_CAN_REORDER)&&!(x&(ACCESS_COHERENT|ACCESS_VOLATILE|ACCESS_ATOMIC));
}
static bool slice82(nir_instr*i,nir_block*d,std::vector<nir_instr*>&plan,unsigned depth){
 if(nir_block_dominates(i->block,d))return true;
 if(!depth||plan.size()>80||i->block->cf_node.parent!=d->cf_node.parent)return false;
 if(std::find(plan.begin(),plan.end(),i)!=plan.end())return true;
 bool ok=i->type==nir_instr_type_load_const||(i->type==nir_instr_type_alu&&nir_instr_can_speculate(i));
 if(i->type==nir_instr_type_intrinsic){
  auto*a=nir_instr_as_intrinsic(i);ok=a->intrinsic==nir_intrinsic_bindless_resource_ir3||a->intrinsic==nir_intrinsic_load_const_ir3;
 }
 if(!ok)return false;
 std::vector<nir_def*>deps;nir_foreach_src(i,gow60::sources,&deps);
 for(auto*x:deps)if(!slice82(nir_def_instr(x),d,plan,depth-1))return false;
 plan.push_back(i);return true;
}
static void pass81(nir_shader*s,unsigned mode){
 if(s->info.stage!=MESA_SHADER_VERTEX)return;
 auto*f=nir_shader_get_entrypoint(s);
 if(s->info.stage!=MESA_SHADER_COMPUTE&&(s->info.writes_memory||s->xfb_info||s->info.stage!=MESA_SHADER_VERTEX))return;
 nir_metadata_require(f,nir_metadata_dominance);
 std::vector<nir_block*>top;
 bool main=false;
 nir_foreach_block(b,f){
   nir_foreach_instr(i,b){
    if(i->type==nir_instr_type_jump)return;
    if(i->type!=nir_instr_type_intrinsic)continue;
    auto*a=nir_instr_as_intrinsic(i);
    if(a->intrinsic==nir_intrinsic_preamble_end_ir3){main=true;continue;}
    if(main&&(a->intrinsic==nir_intrinsic_barrier||a->intrinsic==nir_intrinsic_store_ssbo_ir3||a->intrinsic==nir_intrinsic_image_store||a->intrinsic==nir_intrinsic_bindless_image_store))goto endtop;
   }
   if(main&&b->cf_node.parent==&f->cf_node)top.push_back(b);
 }
 endtop:
 if(top.size()<2)return;
 unsigned moved=0;
 for(unsigned j=1;j<top.size();j++){
  nir_block*d=top[0];
  unsigned tx=0;
  std::map<nir_instr*,unsigned>chain;
  nir_foreach_instr_safe(i,top[j]){
   unsigned dist=0;
   if(eligible82(i,false)){
    if(i->type==nir_instr_type_tex){
      unsigned id=tx++;unsigned select=((mode>>1)&7);
      static const unsigned mask[]={255,15,85,170,51,3,240,63};
      if(!(mask[select]&(1u<<(id%8))))continue;
    }else {
      unsigned pos=(tx++)%3;
      unsigned slot=(mode/32)%8;
      if(slot==7)continue;
      d=top[slot&(1u<<pos)?j-1:0];
    }
    dist=1;
   }else if(i->type==nir_instr_type_alu){
    if(!nir_instr_can_speculate(i))continue;
    std::vector<nir_def*>inputs;nir_foreach_src(i,gow60::sources,&inputs);
    for(auto*x:inputs)dist=std::max(dist,chain[nir_def_instr(x)]);
    if(!dist||dist>(((mode>>8)&3)==0?0u:((mode>>8)&3)==1?6u:((mode>>8)&3)==2?10u:50u))continue;
    dist++;
   }else continue;
   std::vector<nir_instr*>plan;std::vector<nir_def*>deps;nir_foreach_src(i,gow60::sources,&deps);
   bool ok=true;for(auto*x:deps)if(!slice82(nir_def_instr(x),d,plan,30))ok=false;
   if(!ok)continue;
   for(auto*z:plan)nir_instr_move(nir_after_block_before_jump(d),z);
   nir_instr_move(nir_after_block_before_jump(d),i);moved++;chain[i]=dist;
  }
 }
 if(!moved)return;
 nir_progress(true,f,nir_metadata_control_flow);nir_opt_cse(s);nir_opt_dce(s);
 nir_validate_shader(s,"fused consumer");
}

}
namespace gather83 {
static bool addr(nir_intrinsic_instr*x){
 if(x->intrinsic!=nir_intrinsic_load_ssbo_ir3||x->def.bit_size!=32||nir_intrinsic_offset_shift(x)!=2)return false;
 unsigned flags=nir_intrinsic_access(x),need=ACCESS_CAN_REORDER|ACCESS_NON_WRITEABLE|ACCESS_CAN_SPECULATE;
 if((flags&need)!=need||(flags&(ACCESS_ATOMIC|ACCESS_VOLATILE|ACCESS_COHERENT)))return false;
 int p=nir_intrinsic_base(x);if(p<0||p>4092)return false;
 if(!p)return x->src[1].ssa==x->src[2].ssa;
 if(!nir_def_is_alu(x->src[1].ssa))return false;
 auto*a=nir_def_as_alu(x->src[1].ssa);
 if(a->op!=nir_op_iadd||a->def.num_components!=1)return false;
 for(unsigned j=0;j<2;j++)if(a->src[j].src.ssa==x->src[2].ssa&&nir_src_is_const(a->src[1-j].src)&&a->src[1-j].src.ssa->num_components==1&&nir_src_as_uint(a->src[1-j].src)==unsigned(p))return true;
 return false;
}
static void run(nir_shader*s,unsigned mode){
 if(s->info.stage!=MESA_SHADER_VERTEX||s->info.writes_memory||s->xfb_info)return;
 auto*f=nir_shader_get_entrypoint(s);bool changed=false,main=false;
 nir_metadata_require(f,nir_metadata_dominance);
 std::vector<nir_intrinsic_instr*>loads;
 nir_foreach_block(b,f)nir_foreach_instr(i,b){
  if(i->type!=nir_instr_type_intrinsic)continue;
  auto*x=nir_instr_as_intrinsic(i);
  if(x->intrinsic==nir_intrinsic_barrier)return;
  if(x->intrinsic==nir_intrinsic_preamble_end_ir3)main=true;
  if(main&&addr(x))loads.push_back(x);
 }
 std::set<nir_intrinsic_instr*>done;
 for(auto*x:loads)for(auto*y:loads){
  if(x==y||done.count(x)||done.count(y)||x->src[0].ssa!=y->src[0].ssa||x->src[2].ssa!=y->src[2].ssa||nir_intrinsic_access(x)!=nir_intrinsic_access(y))continue;
  int off=nir_intrinsic_base(y)-nir_intrinsic_base(x);
  unsigned n=x->def.num_components,k=y->def.num_components;
  if(off!=int(n)||n+k>4||nir_intrinsic_align(x)<4||nir_intrinsic_align(y)<4)continue;
  if(x->instr.block!=y->instr.block||std::find(loads.begin(),loads.end(),x)>std::find(loads.begin(),loads.end(),y))continue;
  auto g=nir_builder_at(nir_before_instr(&x->instr));
  auto*w=nir_load_ssbo_ir3(&g,n+k,32,x->src[0].ssa,x->src[1].ssa,x->src[2].ssa,.base=nir_intrinsic_base(x),.access=nir_intrinsic_access(x),.align_mul=nir_intrinsic_align_mul(x),.align_offset=nir_intrinsic_align_offset(x),.offset_shift=2);
  nir_def_rewrite_uses(&x->def,nir_channels(&g,w,(1u<<n)-1));
  nir_def_rewrite_uses(&y->def,nir_channels(&g,w,((1u<<k)-1)<<n));
  done.insert(x);done.insert(y);changed=true;
 }
 if(changed){
  nir_progress(true,f,nir_metadata_control_flow);nir_opt_copy_prop(s);nir_opt_dce(s);nir_opt_cse(s);
  if(mode&1)nir_opt_gcm(s,true);
  nir_validate_shader(s,"Adjacent reads");
 }
}
}

namespace decode83 {
static bool lane83(nir_alu_instr*a,unsigned j,unsigned mask){
 auto x=nir_scalar_chase_alu_src(nir_scalar_resolved(&a->def,0),j);
 return nir_scalar_is_const(x)&&nir_scalar_as_uint(x)==mask;
}
static void pass81(nir_shader*s,unsigned mode){
 unsigned m=mode;
 auto*f=nir_shader_get_entrypoint(s);bool main=false,changed=false;
 nir_foreach_block(b,f) nir_foreach_instr_safe(i,b){
  if(i->type==nir_instr_type_intrinsic){
   auto*x=nir_instr_as_intrinsic(i);
   if(x->intrinsic==nir_intrinsic_preamble_end_ir3)main=true;
   continue;
  }
  if(!main||i->type!=nir_instr_type_alu)continue;
  auto*a=nir_instr_as_alu(i);
  if(a->def.num_components!=1||a->def.bit_size!=32)continue;
  auto g=nir_builder_at(nir_before_instr(i));
  if((m&3)&&a->op==nir_op_u2f32 && a->src[0].src.ssa->bit_size==32 && nir_def_is_alu(a->src[0].src.ssa)){
   auto*q=nir_instr_as_alu(nir_def_instr(a->src[0].src.ssa));
   if(q->def.num_components!=1)continue;
   bool lo=(m&1)&&q->op==nir_op_iand&&lane83(q,1,65535);
   bool hi=(m&2)&&q->op==nir_op_ushr&&lane83(q,1,16);
   if(!lo&&!hi)continue;
   auto*w=nir_channel(&g,q->src[0].src.ssa,q->src[0].swizzle[0]);
   auto*half=lo?nir_u2u16(&g,w):nir_u2u16(&g,nir_ushr_imm(&g,w,16));
   nir_def_rewrite_uses(&a->def,nir_u2f32(&g,half));changed=true;
  }
  if((m&4)&&a->op==nir_op_icsel_eqz){
   nir_def *x[2];bool ok=true;
   for(unsigned j=0;j<2;j++){
    auto*q=a->src[1+j].src.ssa;
    if(!nir_def_is_alu(q)||q->num_components!=1){ok=false;break;}
    auto*y=nir_instr_as_alu(nir_def_instr(q));
    if(y->op!=nir_op_u2f32||y->src[0].src.ssa->num_components!=1||y->src[0].src.ssa->bit_size!=32){ok=false;break;}
    x[j]=y->src[0].src.ssa;
   }
   if(!ok)continue;
   auto*h=nir_channel(&g,a->src[0].src.ssa,a->src[0].swizzle[0]);
   nir_def_rewrite_uses(&a->def,nir_u2f32(&g,nir_icsel_eqz(&g,h,x[0],x[1])));changed=true;
  }
 }
 if(changed){
  nir_progress(true,f,nir_metadata_control_flow);nir_opt_dce(s);nir_opt_copy_prop(s);nir_opt_cse(s);
  if(m&8)nir_opt_gcm(s,true);
  nir_validate_shader(s,"move u2f after selection");
 }
}

}
namespace flow83 {
static void pass81(nir_shader*s,unsigned mode){
 auto*f=nir_shader_get_entrypoint(s);
 unsigned mask=mode-1;
 if(mask&1){
   nir_opt_peephole_select_options opt{.limit=static_cast<uint8_t>((mask&2)?128:40),.indirect_load_ok=false,.expensive_alu_ok=false};
   nir_opt_peephole_select(s,&opt);
 }
 if(mask&4)nir_opt_gcm(s,false);
 if(mask&8)nir_opt_algebraic_sorts(s);
 for(int i=0;i<3;i++){
   bool change=nir_opt_cse(s);
   change|=nir_opt_copy_prop(s);
   change|=nir_opt_constant_folding(s);
   change|=nir_opt_remove_phis(s);
   change|=nir_opt_dce(s);
   if(!change)break;
 }
 if(mask&16)nir_opt_sink(s,nir_move_options(nir_move_const_undef|nir_move_load_input));
 if(mask&32)nir_opt_move(s,nir_move_comparisons);
 nir_validate_shader(s,"Lab83");
}

}
namespace prefix83 {
// NIR 32-bit shifts use the low five bits. Only match ranks below 64.
namespace rank83 {
static bool op(nir_scalar v,nir_op k){
 return nir_def_is_alu(v.def)&&nir_scalar_alu_op(v)==k;
}
static nir_scalar child(nir_scalar v,unsigned i){return nir_scalar_chase_alu_src(v,i);}
static bool literal(nir_scalar v,unsigned x){
 return v.def->bit_size==32&&nir_scalar_is_const(v)&&nir_scalar_as_uint(v)==x;
}
static bool same(nir_scalar a,nir_scalar b){return a.def==b.def&&a.comp==b.comp;}
static bool term(nir_scalar v,nir_scalar&idx,bool&high){
 if(!op(v,nir_op_bit_count)||v.def->bit_size!=32)return false;
 auto n=child(v,0);
 if(n.def->bit_size!=32||!op(n,nir_op_inot))return false;
 auto m=child(n,0);
 if(!op(m,nir_op_bcsel))return false;
 auto pred=child(m,0);
 if(!op(pred,nir_op_ult)||!literal(child(pred,1),32))return false;
 idx=child(pred,0);
 high=literal(child(m,1),~0u);
 if(!high&&!literal(child(m,2),0))return false;
 auto sh=child(m,high?2:1);
 return op(sh,nir_op_ishl)&&literal(child(sh,0),~0u)&&same(child(sh,1),idx);
}
static bool local(nir_scalar v){
 return nir_def_is_intrinsic(v.def)&&nir_scalar_intrinsic_op(v)==nir_intrinsic_load_local_invocation_id&&v.comp==0;
}
static void run(nir_shader*s,unsigned mode){
 if(s->info.stage!=MESA_SHADER_COMPUTE||s->info.workgroup_size_variable||s->info.workgroup_size[0]>64)return;
 auto*f=nir_shader_get_entrypoint(s);bool changed=false;
 nir_foreach_block(b,f)nir_foreach_instr_safe(i,b){
  if(i->type!=nir_instr_type_alu)continue;
  auto*a=nir_instr_as_alu(i);
  if(a->op!=nir_op_iadd||a->def.num_components!=1||a->def.bit_size!=32)continue;
  nir_scalar sum=nir_scalar_resolved(&a->def,0),x,y;bool h,j;
  if(!term(child(sum,0),x,h)||!term(child(sum,1),y,j)||h==j||!same(x,y))continue;
  if(x.def->bit_size!=32||x.def->num_components!=1||!op(x,nir_op_iand)||
     !(local(child(x,0))||local(child(x,1))))continue;
  nir_def_rewrite_uses(&a->def,x.def);changed=true;
 }
 if(!changed)return;
 nir_progress(true,f,nir_metadata_control_flow);nir_opt_dce(s);nir_opt_cse(s);
 if(mode&1)nir_opt_gcm(s,true);
 if(mode&2)nir_opt_move(s,nir_move_all);
 if(mode&4)nir_opt_sink(s,nir_move_options(nir_move_const_undef|nir_move_alu));
 nir_validate_shader(s,"64 lane prefix rank");
}
}
static void pass81(nir_shader*s,unsigned m){rank83::run(s,m-1);}

}
static unsigned mix83(unsigned x){
 x*=0x9e3779b9u;x=(x^(x>>16))*0x7feb352du;x=(x^(x>>15))*0x846ca68bu;return x^(x>>16);
}
static void pass81(nir_shader*s,unsigned mode){
 unsigned h=mix83(mode);
 if(s->info.stage==MESA_SHADER_VERTEX){
   if(h&8)gather83::run(s,h>>4);
   decode83::pass81(s,1+h%15);
 }else if(s->info.stage==MESA_SHADER_COMPUTE){
   prefix83::pass81(s,1+(h%8));
 }
 if(h&128)flow83::pass81(s,1+((h>>8)&63));
 else if(h&256)nir_opt_gcm(s,true);
}
static void tune83(ir3_shader_options&opt,unsigned m,const ir3_shader_variant*v){
 if(!m)return;
 unsigned h=mix83(m+1891);
 auto&q=gow78::rules[h%std::size(gow78::rules)];
 if(h&1024)opt.gow78=q.mode;
 if(h&2048)opt.gow79=q.late&~128u;
 if(h&4096)opt.gow53=67+((h>>16)&3);
 if(h&8192){
  unsigned cap=std::clamp(int(2*(v->info.max_reg+1))-int((h>>20)&3),2,63);
  opt.gow78=(opt.gow78&~8191u)|(cap<<7)|((h>>24)&127u)|3u;
 }
}

}
extern "C" void tu_gow83_lower(nir_shader*s,unsigned mode){
 if(mode>=769&&mode<1024)gow83::window::pass81(s,mode-768);
 else if(mode>=513&&mode<577)gow83::flow83::pass81(s,mode-512);
 else if(mode>=257&&mode<272)gow83::decode83::pass81(s,mode-256);
 else if(mode&&mode<256)gow83::pass81(s,mode);
}
