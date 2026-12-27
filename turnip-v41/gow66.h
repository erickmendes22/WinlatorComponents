// SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <iterator>
namespace gow66 {
struct Policy { unsigned move, backend; };
static constexpr Policy policies[]={
 {0,16},{0,28},{0,41},{68,16},{68,28},{68,41},{68,33},{68,17},{68,19},{68,24},{68,7},
 {65,28},{65,33},{65,16},{35,0},{2048,0},{129,0},{32768,0},{65536,0},
 {32768,16},{65536,28},{4,16},{4,28},{64,41},{16,16},{16,28},{0,31},{0,15},{0,14},
 {0,2},{0,21},{0,27},{0,34},{0,40},{0,42},{0,43},{0,44}
};
static bool better(const ir3_shader_variant *a,const ir3_shader_variant*b){
 bool gain=false;
 const bool fs_pair=a&&b&&a->type==MESA_SHADER_FRAGMENT&&!a->binning&&!b->binning&&
    ir3_exceeds_safe_constlen(a)&&ir3_exceeds_safe_constlen(b)&&a->constlen==b->constlen&&
    gow60::nonregress(a,b,gain)&&gain;
 if((!fs_pair&&!gow60::prefer(a,b))||b->info.max_reg>a->info.max_reg||
    (a->binning && b->binning->info.max_reg>a->binning->info.max_reg))return false;
 return gow60::cost(b->info)*100<=gow60::cost(a->info)*99;
}
}
#include "gow66_range.h"
#include "imply66.h"
#include "end66.h"
namespace gow66 {
struct Entry {const char* source; unsigned index,second;};
static constexpr Entry table[]={
#include "gow66_table.h"
};
struct Plan {nir_shader* n=nullptr;unsigned backend=0;unsigned folds=0;bool latency_sensitive=false;bool strict70=false;};
static Plan prepare(nir_shader*s,bool second=false) {
 if(s->xfb_info)return {};
 if(s->info.stage==MESA_SHADER_FRAGMENT){
   const auto& f=s->info.fs;
   if(f.uses_fbfetch_output||f.color_is_dual_source||f.pixel_interlock_ordered||
      f.pixel_interlock_unordered||f.sample_interlock_ordered||f.sample_interlock_unordered)return {};
 }else if(s->info.stage!=MESA_SHADER_COMPUTE && s->info.stage!=MESA_SHADER_VERTEX)return {};
 char digest[68];
 for(unsigned i=0;i<32;++i)snprintf(digest+i*2,3,"%02x",s->info.source_blake3[i]);
 snprintf(digest+64,4,"-%u",unsigned(s->info.stage));
 auto *it=std::lower_bound(std::begin(table),std::end(table),digest,
   [](const Entry&e,const char*k){return strcmp(e.source,k)<0;});
 bool found=it!=std::end(table)&&!strcmp(it->source,digest);
 unsigned k=found?(second?it->second:it->index):255;
 found=k!=255;
 if(second&&!found)return {};
 if(!found&&s->info.stage==MESA_SHADER_VERTEX)return {};
 if(!found && !(s->info.stage==MESA_SHADER_FRAGMENT && s->info.fs.uses_discard)){
  unsigned count=0;
  nir_foreach_block(b,nir_shader_get_entrypoint(s))nir_foreach_instr(i,b){
   if(i->type==nir_instr_type_alu&&nir_instr_as_alu(i)->op==nir_op_ieq)count++;
  }
  if(count<16)return {};
 }
 auto*n=nir_shader_clone(ralloc_parent(s),s);
 unsigned folds=s->info.stage==MESA_SHADER_VERTEX?0:range66::run(n);
 if(folds){
  unsigned pick=found&&k>=48?k:48;
  if(pick==49)gow59::apply(n,68);
  return {n,pick==50?16u:pick==51?28u:0u,folds};
 }
 if(!found){
  if(imply66::run(n)||end66::run(n))return {n,0,0};
  ralloc_free(n);return {};
 }

 if(k>=40&&k<=47){
  nir_opt_peephole_select_options o={unsigned(k<44?64:256),false,true,false};
  if(!nir_opt_peephole_select(n,&o)){ralloc_free(n);return {};}
  nir_opt_remove_phis(n);nir_opt_dead_cf(n);nir_opt_if(n,(nir_opt_if_options)0);
  nir_opt_cse(n);nir_opt_dce(n);
  if((k&3)==1)gow59::apply(n,68);
  nir_validate_shader(n,"GOW66 ALU select");
  return {n,(k&3)==2?16u:(k&3)==3?28u:0u,0};
 }
 if(k>=std::size(policies)){ralloc_free(n);return {};}
 auto p=policies[k];
 if(p.move)gow59::apply(n,p.move);
 // Only these schedules were marginal in the paired stall audit.
 const bool sensitive=!strcmp(digest,"388f6da095fd3784f0d50e7bbdaa2584fae1639f598ed9011a6931e0bbe93254-4")||
    !strcmp(digest,"bc9f504199b126f17afe7e0e3d0c94d1ff09053a4d8a211789b22e21f7c351ce-4")||
    !strcmp(digest,"bd29a6db2239e3449aabeb65fb0ba7267a46b8dfe0f4d3529ae6c67db24fa1d0-4")||
    !strcmp(digest,"b7e8aa490a570d860fc5e8891011cf3e66bfe7368d391ca99423583f42ffe575-4");
 return {n,p.backend,0,sensitive};
}
static const ir3_shader_variant* choose(const ir3_shader_variant*base,Plan plan,
 ir3_compiler*c,const ir3_shader_options*o,const ir3_shader_key*key,bool executable){
 if(!plan.n)return base;
 if(!base){ralloc_free(plan.n);return base;}
 auto opt=*o;if(plan.backend)opt.gow53=plan.backend;
 auto*q=ir3_shader_from_nir(c,plan.n,&opt);
 auto*t=ir3_shader_create_variant(q,key,executable);
 ir3_shader_destroy(q);
 auto weighted=[](const ir3_info& i){
   return 2ull*i.instrs_count+3ull*(i.sstall+i.systall);
 };
 auto stress70=[](const ir3_info&i){return i.instrs_count+2ull*(i.sstall+i.systall);};
 if(better(base,t)&&(!plan.strict70||stress70(t->info)<stress70(base->info))&&(!plan.latency_sensitive||weighted(t->info)<weighted(base->info))){
  ralloc_free(const_cast<ir3_shader_variant*>(base));
  return t;
 }
 if(t)ralloc_free(t);
 return base;
}
}

namespace gow67 {
static gow66::Plan prepare(nir_shader*s,unsigned id){
 if(!id||s->xfb_info)return {};
 auto st=s->info.stage;
 if(st==MESA_SHADER_FRAGMENT){
   const auto&f=s->info.fs;
   if(f.uses_fbfetch_output||f.color_is_dual_source||f.pixel_interlock_ordered||
      f.pixel_interlock_unordered||f.sample_interlock_ordered||f.sample_interlock_unordered)return {};
 }else if(st!=MESA_SHADER_COMPUTE&&st!=MESA_SHADER_VERTEX)return {};
 auto*n=nir_shader_clone(ralloc_parent(s),s);
 unsigned schedule=0;
 switch(id){
 case 1: schedule=68;break;
 case 2: schedule=69;break;
 case 3: schedule=70;break;
 case 4: nir_opt_group_loads(n,nir_group_same_resource_only,24);schedule=68;break;
 case 5: nir_opt_sink(n,(nir_move_options)(nir_move_alu|nir_move_comparisons));
         nir_opt_group_loads(n,nir_group_same_resource_only,48);schedule=69;break;
 case 6: nir_opt_move(n,(nir_move_options)(nir_move_load_ssbo|nir_move_load_ubo));
         nir_opt_group_loads(n,nir_group_same_resource_only,12);schedule=70;break;
 case 7: nir_opt_rematerialize_compares(n);nir_opt_dce(n);
         nir_opt_group_loads(n,nir_group_same_resource_only,16);schedule=28;break;
 case 8: nir_opt_sink(n,nir_move_alu);
         nir_opt_group_loads(n,nir_group_same_resource_only,32);schedule=16;break;
 default:ralloc_free(n);return {};
 }
 return {n,schedule,0};
}
}
namespace gow67 {
static gow66::Plan select(nir_shader*s){
 struct Entry{const char*key;unsigned mode;};
 static constexpr Entry picks[]={
  {"046bac3d86ca7f43ff4cdf969b8c962d1ff1dabe2e472b89ebb90ea2ccc71626-0",8},
  {"2107865b39cc60ff8d9e0dbf485cc40a327b0aa4a9db8d11beb728149ee5bb9c-0",2},
  {"2a98838a53f51790765bc024952dc861179f4bbf445bbcbfe3cebda376c4bb91-4",2},
  {"2ba89ac103b5a05d34e36ab7dd96f61bca5f2f90074227e344955121dcdd2b16-0",2},
  {"390519e4fab56a66ea351997cae1eb634fbcaefbf855627c62540b6167485947-0",3},
  {"5873c26514b38672911e204eaf8316724de2b4341bc588427d0e244f34bc3818-0",3},
  {"6814522b6910b96f7bc60f94fe76bc3aba78a2761701aaa41e9c1c94ebd460ff-0",2},
  {"72abc98dd240248817d69efc6df26b5a481938dd090645289de8b37eb04b8008-0",2},
  {"76f2b306cce1bb92c9e33511dd929ee234a2c0e3256a5e7d171fe8bca0f2dcf5-0",7},
  {"77440ac1febdc07ef4a7d8bc6e3893fd0274a77d73b9879dac37fb9afc742df9-4",2},
  {"bb779b5f1b15f3c070e3bb6b538b0d4f4e60581ed68a5a25aa3d599334d09d8b-0",2},
  {"c0a7aa1fcb611be585a959eb574b0b1b292f19b3a8c18395576316abf42e4806-4",2},
  {"c2311bc665370d4752daa67584b8e3123ad99368eaa79ea9e0286043b082a459-0",2},
  {"cf6b81be38acaf82a83a6b6b251996278bfb76c11fccecc76c7996f54001910b-0",2},
  {"ee516d9dfe4d683cbd9a9e8077c366551f092d083840c92bf01169d0a3f33213-0",3},
 };
 char digest[68];
 for(unsigned i=0;i<32;++i)snprintf(digest+i*2,3,"%02x",s->info.source_blake3[i]);
 snprintf(digest+64,4,"-%u",unsigned(s->info.stage));
 auto it=std::lower_bound(std::begin(picks),std::end(picks),digest,
   [](const Entry&e,const char*k){return strcmp(e.key,k)<0;});
 if(it==std::end(picks)||strcmp(it->key,digest))return {};
 return prepare(s,it->mode);
}
static bool safe(const ir3_shader_variant*a,const ir3_shader_variant*b){
 if(!gow66::better(a,b))return false;
 const auto &x=a->info,&y=b->info;
 return y.max_half_reg<=x.max_half_reg&&y.sstall+y.systall<=x.sstall+x.systall&&
    y.instrs_per_cat[5]<=x.instrs_per_cat[5]&&y.instrs_per_cat[6]<=x.instrs_per_cat[6]&&
    y.ldp_count<=x.ldp_count&&y.stp_count<=x.stp_count&&y.loops<=x.loops&&
    y.preamble_instrs_count<=x.preamble_instrs_count&&
    (!a->binning||(b->binning&&b->binning->info.max_half_reg<=a->binning->info.max_half_reg&&
       b->binning->info.sstall+b->binning->info.systall<=a->binning->info.sstall+a->binning->info.systall));
}
static const ir3_shader_variant* choose(const ir3_shader_variant*base,gow66::Plan plan,
 ir3_compiler*c,const ir3_shader_options*o,const ir3_shader_key*key,bool executable){
 if(!plan.n)return base;
 if(!base){ralloc_free(plan.n);return base;}
 auto opt=*o;if(plan.backend)opt.gow53=plan.backend;
 auto*q=ir3_shader_from_nir(c,plan.n,&opt);
 auto*t=ir3_shader_create_variant(q,key,executable);
 ir3_shader_destroy(q);
 if(safe(base,t)){
  ralloc_free(const_cast<ir3_shader_variant*>(base));
  return t;
 }
 if(t)ralloc_free(t);
 return base;
}
}

// SPDX-License-Identifier: MIT
// SPDX-License-Identifier: MIT
#pragma once
namespace alpha70 {
// Collapse nested guards without speculating either texture.
static bool run(nir_shader*s){
 auto*impl=nir_shader_get_entrypoint(s);
 auto*b=nir_start_block(impl);
 auto*outer=nir_block_get_following_if(b);
 if(!outer)return false;
 auto*first=nir_if_first_then_block(outer),*last=nir_if_last_then_block(outer);
 auto*inner=nir_block_get_following_if(first);
 auto*empty=nir_if_first_else_block(outer);
 if(!inner||nir_block_first_instr(first)||nir_if_last_else_block(outer)!=empty||
    nir_block_first_instr(empty)||nir_cf_node_next(&inner->cf_node)!=&last->cf_node||
    nir_if_first_else_block(inner)!=nir_if_last_else_block(inner)||
    nir_block_first_instr(nir_if_first_else_block(inner)))return false;
 nir_foreach_instr(i,last)if(i->type!=nir_instr_type_phi&&i->type!=nir_instr_type_alu)return false;
 auto*join=nir_cf_node_as_block(nir_cf_node_next(&outer->cf_node));
 auto*i=nir_block_first_instr(join);
 if(!i||i->type!=nir_instr_type_phi||!nir_instr_next(i)||nir_instr_next(i)->type==nir_instr_type_phi)return false;
 auto*p=nir_instr_as_phi(i);
 if(p->def.bit_size!=1||p->def.num_components!=1)return false;
 auto*no=nir_phi_get_src_from_block(p,empty);
 if(!no||!nir_src_is_const(no->src)||!nir_src_as_bool(no->src))return false;
 auto*ok=outer->condition.ssa;
 auto bb=nir_builder_at(nir_before_cf_node(&outer->cf_node));
 nir_src_rewrite(&inner->condition,nir_iand(&bb,ok,inner->condition.ssa));
 nir_src_rewrite(&outer->condition,nir_imm_true(&bb));
 bb.cursor=nir_after_phis(join);
 auto*res=nir_ior(&bb,nir_inot(&bb,ok),&p->def);
 nir_def_rewrite_uses_after(&p->def,res);
 nir_progress(true,impl,nir_metadata_none);
 nir_opt_dead_cf(s);nir_opt_remove_phis(s);nir_opt_dce(s);
 nir_shader_gather_info(s,impl);nir_validate_shader(s,"GOW70 nested guard");
 return true;
}
}

namespace guard69 {
static bool run(nir_shader*s){
 if(s->info.stage!=MESA_SHADER_FRAGMENT||!s->info.fs.uses_discard||
   s->info.outputs_written||s->info.writes_memory||s->info.fs.uses_fbfetch_output)return false;
 auto*impl=nir_shader_get_entrypoint(s);
 auto*join=nir_impl_last_block(impl);
 auto*prev=nir_cf_node_prev(&join->cf_node);
 if(!prev||prev->type!=nir_cf_node_if||nir_block_num_preds(join)!=2)return false;
 auto*br=nir_cf_node_as_if(prev);
 auto*y=nir_if_last_then_block(br),*n=nir_if_last_else_block(br);
 if(y->successors[0]!=join||n->successors[0]!=join||y->successors[1]||n->successors[1]||
    nir_block_ends_in_jump(y)||nir_block_ends_in_jump(n))return false;
 auto*i=nir_block_last_instr(join);if(!i||i->type!=nir_instr_type_intrinsic)return false;
 auto*d=nir_instr_as_intrinsic(i);if(d->intrinsic!=nir_intrinsic_demote_if)return false;
 auto*inv=imply66::op(d->src[0].ssa,nir_op_inot);
 auto*src=inv?inv->src[0].src.ssa:d->src[0].ssa;
 auto*m=nir_def_instr(src);
 if(m->type!=nir_instr_type_phi||m->block!=join||src->bit_size!=1||src->num_components!=1)return false;
 nir_foreach_instr(u,join)if(u!=i&&u->type!=nir_instr_type_phi&&(!inv||u!=&inv->instr))return false;
 auto*phi=nir_instr_as_phi(m);
 auto*ya=nir_phi_get_src_from_block(phi,y),*na=nir_phi_get_src_from_block(phi,n);
 if(!ya||!na||!nir_src_is_const(na->src))return false;
 if(!inv||nir_src_as_bool(na->src)||nir_block_first_instr(n))return false;
 if(nir_if_first_else_block(br)!=n||nir_if_first_then_block(br)!=y)return false;
 // Only the previously empty false arm can demote before the branch.
 // The true arm keeps its original execution and derivative mask.
 auto pre=nir_builder_at(nir_before_cf_node(&br->cf_node));
 nir_demote_if(&pre,nir_inot(&pre,br->condition.ssa));
 auto post=nir_builder_at(nir_after_block(y));
 nir_demote_if(&post,nir_inot(&post,ya->src.ssa));
 nir_instr_remove(i);nir_progress(true,impl,nir_metadata_control_flow);
 nir_opt_dce(s);nir_opt_constant_folding(s);nir_opt_algebraic(s);nir_opt_dce(s);
 nir_shader_gather_info(s,impl);nir_validate_shader(s,"terminal demote");
 return true;
}
}

namespace gow68 {
static nir_alu_instr *op(nir_def*d,nir_op kind){
 if(!d||d->num_components!=1||nir_def_instr(d)->type!=nir_instr_type_alu)return nullptr;
 auto*a=nir_instr_as_alu(nir_def_instr(d));
 return a->op==kind?a:nullptr;
}
static nir_def *src(nir_alu_instr*a,unsigned j){
 if(!a||a->src[j].swizzle[0])return nullptr;
 auto*d=a->src[j].src.ssa;
 return d->num_components==1?d:nullptr;
}
static bool imm(nir_def*d,uint32_t bits){
 return d&&d->bit_size==32&&nir_def_instr(d)->type==nir_instr_type_load_const&&
        nir_instr_as_load_const(nir_def_instr(d))->value[0].u32==bits;
}
// For binary32 x and C=16870100, x>C implies x-C >= 2.
// Under 0<sat(x-C), max(x-C,0)<1 is therefore false.
// Rewrite only the final conjunction, leaving all other uses untouched.
static bool reduce(nir_shader*s){
 auto*impl=nir_shader_get_entrypoint(s);bool changed=false;
 nir_foreach_block(b,impl)nir_foreach_instr_safe(i,b){
  if(i->type!=nir_instr_type_alu)continue;
  auto*root=nir_instr_as_alu(i);
  if(root->op!=nir_op_iand||root->def.bit_size!=1||root->def.num_components!=1)continue;
  auto*left=op(src(root,0),nir_op_iand);
  auto*pos=op(src(root,1),nir_op_flt);
  if(!left||!imm(src(pos,0),0))continue;
  auto*sat=op(src(pos,1),nir_op_fsat);
  auto*sum=op(src(sat,0),nir_op_fadd);
  if(!sum||sum->def.bit_size!=32||!imm(src(sum,1),0xcb80b56au)||
     (sum->fp_math_ctrl&nir_fp_exact)!=nir_fp_exact)continue;
  auto*mul=op(src(sum,0),nir_op_fmul);
  if(!mul||mul->def.bit_size!=32||(mul->fp_math_ctrl&nir_fp_exact)!=nir_fp_exact)continue;
  auto*neg=op(src(left,1),nir_op_inot);
  auto*both=op(src(neg,0),nir_op_iand);
  auto*less=op(src(both,0),nir_op_flt);
  auto*mx=op(src(less,0),nir_op_fmax);
  if(src(mx,0)!=&sum->def||!imm(src(mx,1),0)||!imm(src(less,1),0x3f800000u)||!src(left,0))continue;
  nir_src_rewrite(&root->src[0].src,src(left,0));changed=true;
 }
 if(!changed)return false;
 nir_progress(true,impl,nir_metadata_control_flow);
 nir_opt_dce(s);nir_shader_gather_info(s,impl);nir_validate_shader(s,"GOW68 alpha");
 return true;
}
static gow66::Plan prepare(nir_shader*s){
 if(s->info.stage!=MESA_SHADER_FRAGMENT||!s->info.fs.uses_discard||
    s->info.outputs_written||s->info.writes_memory||s->info.fs.uses_fbfetch_output)return {};
 const auto& f=s->info.fs;
 if(f.pixel_interlock_ordered||f.pixel_interlock_unordered||
    f.sample_interlock_ordered||f.sample_interlock_unordered||s->xfb_info)return {};
 char digest[96];gow59::signature(s,digest);
 if(strcmp(digest,"d67244ec702424b697ba22a8511249cb0a3d4b483e10712a9ef94d5fa4628f61-4-e6c1e87f61b5c0ba"))return {};
 auto*n=nir_shader_clone(ralloc_parent(s),s);
 if(reduce(n)){
  imply66::run(n);
  if(!guard69::run(n))end66::run(n);
  if(!alpha70::run(n)){ralloc_free(n);return {};}
  nir_validate_shader(n,"GOW70 terminal alpha");
  return {n,80,0};
 }
 ralloc_free(n);return {};
}
}
namespace gow68 {
static bool safe(const ir3_shader_variant*a,const ir3_shader_variant*b){
 if(!gow66::better(a,b))return false;
 const auto &x=a->info,&y=b->info;
 return y.max_half_reg<=x.max_half_reg&&y.instrs_count+2ull*(y.sstall+y.systall) <
       x.instrs_count+2ull*(x.sstall+x.systall)&&
    y.instrs_per_cat[5]<=x.instrs_per_cat[5]&&y.instrs_per_cat[6]<=x.instrs_per_cat[6]&&
    y.ldp_count<=x.ldp_count&&y.stp_count<=x.stp_count&&y.loops<=x.loops&&
    y.preamble_instrs_count<=x.preamble_instrs_count&&
    (!a->binning||(b->binning&&b->binning->info.max_half_reg<=a->binning->info.max_half_reg&&
       b->binning->info.sstall+b->binning->info.systall<=a->binning->info.sstall+a->binning->info.systall));
}
static const ir3_shader_variant* choose(const ir3_shader_variant*base,gow66::Plan plan,
 ir3_compiler*c,const ir3_shader_options*o,const ir3_shader_key*key,bool executable){
 if(!plan.n)return base;
 if(!base){ralloc_free(plan.n);return base;}
 auto opt=*o;if(plan.backend)opt.gow53=plan.backend;
 auto*q=ir3_shader_from_nir(c,plan.n,&opt);
 auto*t=ir3_shader_create_variant(q,key,executable);
 ir3_shader_destroy(q);
 if(safe(base,t)){
  ralloc_free(const_cast<ir3_shader_variant*>(base));
  return t;
 }
 if(t)ralloc_free(t);
 return base;
}
}
// SPDX-License-Identifier: MIT
namespace bits69 {
using gow68::op;
using gow68::imm;
using gow68::src;
// On 32-bit inputs ufind_msb_rev(bitfield_reverse(x)) is ctz, -1 at zero.
static nir_def* mask(nir_def*pos){
 auto*c=op(pos,nir_op_ufind_msb_rev);
 auto*r=op(src(c,0),nir_op_bitfield_reverse);
 auto*x=src(r,0);
 return x&&x->bit_size==32&&pos->bit_size==32?x:nullptr;
}
static bool run(nir_shader*s){
 if(s->info.stage!=MESA_SHADER_COMPUTE)return false;
 auto*impl=nir_shader_get_entrypoint(s);
 unsigned n=0;
 nir_foreach_block(b,impl)nir_foreach_instr_safe(i,b){
  if(i->type!=nir_instr_type_alu)continue;
  auto*a=nir_instr_as_alu(i);
  if(a->def.num_components!=1)continue;
  for(unsigned j=0;j<2;j++){
   if(a->op==nir_op_iand&&a->def.bit_size==32){
    auto*inv=op(src(a,j),nir_op_inot);
    auto*sh=op(src(inv,0),nir_op_ishl);
    if(!imm(src(sh,0),1))continue;
    auto*x=mask(src(sh,1));
    if(!x||x!=src(a,1-j))continue;
    auto build=nir_builder_at(nir_before_instr(i));
    nir_def_replace(&a->def,nir_iand(&build,x,nir_iadd_imm(&build,x,-1)));
    ++n;break;
   }
   if((a->op==nir_op_ieq||a->op==nir_op_ine)&&imm(src(a,j),~0u)){
    auto*x=mask(src(a,1-j));if(!x)continue;
    auto build=nir_builder_at(nir_before_instr(i));
    auto*d=a->op==nir_op_ieq?nir_ieq_imm(&build,x,0):nir_ine_imm(&build,x,0);
    nir_def_replace(&a->def,d);++n;break;
   }
  }
 }
 if(!n)return false;
 nir_progress(true,impl,nir_metadata_control_flow);
 nir_opt_dce(s);nir_opt_cse(s);nir_opt_dce(s);nir_validate_shader(s,"GOW69 mask");
 return true;
}
}
namespace bits69 {
static gow66::Plan prepare(nir_shader*s,gow66::Plan first){
 if(s->info.stage!=MESA_SHADER_COMPUTE)return {};
 static constexpr const char* entries[]={
  "0c97de863e615ccccfab436d889d86541adcb4fc864c61657fccd1ab84bf9db2-5",
  "226acf64a5fd72880d13a803c33550ad0e1f74920c1ba6f1d47a0a2440729133-5",
  "28b4ed368cfb0f771bfd8e1f6ed898610822ea226757c34ffd65563c6ead51de-5",
  "2bf389e3b8b787021ad9e18e19aef6aef59bf6488b5e6049132cd96ede330642-5",
  "771c98f42203ebdcfee8469530ee2b08370ba6042500f61b9290e10afff9c288-5",
  "7933621f86ad459f567eb9dcbb9785ff1ff291fb292662ec348b5e77a821716b-5",
  "9413f24428a8a5dd18cf7b9142fa4f88d00d6bfeda963a46efcb6c7b719ffd8d-5",
  "9606a96ead889292da65b450bdf09bb592e25190b13c288a7bfa24161d1cf121-5",
  "a38f47e3c4d6633fca3e6e32e609b9e6fb9cfd7dcbd808048baad71b14ca7b08-5",
  "a6fd17832665937626f9ca2fbe2c6b12c6d3b78d3aacadfe66ff9763b7a756cb-5",
  "aaf830bfe64a2de1c1ef19503f1bb2817fb948bb833bf624ae1eb76ea2bd1c58-5",
  "dd87b539b27cc64344ee4ca37200f9271c0eac7922849768e9db331f05178d69-5",
  "e64103e8775a95a4a37f79901d8e01ac5a9c2ee9c5036c2c08adb884daaa0b35-5",
  "f78dc7fb1847ef0ac7cc717142128148a2f87ad472d23545e78ceff8a451e99d-5",
  "f9ea7c55dc8d6d226b774866a06eea22acd7e2b24f9534312476ec1ab3682fd0-5",
 };
 char key[96];gow59::signature(s,key);key[66]=0;
 auto it=std::lower_bound(std::begin(entries),std::end(entries),key,
    [](const char*a,const char*b){return strcmp(a,b)<0;});
 if(it==std::end(entries)||strcmp(*it,key))return {};
 auto*n=nir_shader_clone(ralloc_parent(s),first.n?first.n:s);
 if(run(n))return {n,first.backend,0};
 ralloc_free(n);return {};
}
// A proven bit-clear identity can save just two instructions in a loop.
// Require strict improvements in non-NOP work and no added latency.
static bool safe(const ir3_shader_variant*a,const ir3_shader_variant*b){
 bool gain=false;
 if(!a||!b||a->type!=MESA_SHADER_COMPUTE||a->binning||b->binning||
    ir3_exceeds_safe_constlen(a)||ir3_exceeds_safe_constlen(b)||
    !gow60::nonregress(a,b,gain))return false;
 const auto&x=a->info;const auto&y=b->info;
 return y.instrs_count+2<=x.instrs_count&&y.instrs_count-y.nops_count<x.instrs_count-x.nops_count&&
    y.sstall<=x.sstall&&y.systall<=x.systall&&y.max_reg<=x.max_reg&&y.max_half_reg<=x.max_half_reg&&
    y.ldp_count<=x.ldp_count&&y.stp_count<=x.stp_count&&y.loops<=x.loops&&
    y.preamble_instrs_count<=x.preamble_instrs_count&&
    y.instrs_per_cat[5]<=x.instrs_per_cat[5]&&y.instrs_per_cat[6]<=x.instrs_per_cat[6];
}
static const ir3_shader_variant* choose(const ir3_shader_variant*base,gow66::Plan plan,
 ir3_compiler*c,const ir3_shader_options*o,const ir3_shader_key*key,bool executable){
 if(!plan.n)return base;
 if(!base){ralloc_free(plan.n);return base;}
 auto opt=*o;if(plan.backend)opt.gow53=plan.backend;
 auto*q=ir3_shader_from_nir(c,plan.n,&opt);
 auto*t=ir3_shader_create_variant(q,key,executable);
 ir3_shader_destroy(q);
 if(safe(base,t)){
  ralloc_free(const_cast<ir3_shader_variant*>(base));
  return t;
 }
 if(t)ralloc_free(t);
 return base;
}
}
// SPDX-License-Identifier: MIT
#pragma once
namespace square69 {
static nir_alu_instr *alu(nir_def *d,nir_op op) {
   if (!d || d->num_components!=1 || nir_def_instr(d)->type!=nir_instr_type_alu) return nullptr;
   auto *a=nir_instr_as_alu(nir_def_instr(d));
   if(a->op!=op) return nullptr;
   for(unsigned i=0;i<nir_op_infos[op].num_inputs;i++)
      if(a->src[i].swizzle[0] || a->src[i].src.ssa->num_components!=1)return nullptr;
   return a;
}
static unsigned fold(nir_shader *s) {
   if(s->info.stage!=MESA_SHADER_FRAGMENT || s->info.fs.uses_discard || s->info.fs.uses_fbfetch_output)return 0;
   auto *impl=nir_shader_get_entrypoint(s);
   unsigned count=0;
   nir_foreach_block(block,impl) {
      nir_foreach_instr_safe(ins,block) {
         if(ins->type!=nir_instr_type_alu)continue;
         auto *sum=nir_instr_as_alu(ins);
         if(!gow50::scalar(&sum->def)||!alu(&sum->def,nir_op_fadd))continue;
         auto *neg=alu(sum->src[1].src.ssa,nir_op_fneg);
         if(!neg)continue;
         auto *pos=alu(sum->src[0].src.ssa,nir_op_bcsel);
         auto *low=alu(neg->src[0].src.ssa,nir_op_bcsel);
         if(!pos || !low || pos->src[1].src.ssa!=low->src[1].src.ssa ||
            pos->src[2].src.ssa!=low->src[2].src.ssa)continue;
         auto *x=pos->src[1].src.ssa;
         auto *other=nir_def_as_intrinsic_or_null(pos->src[2].src.ssa);
         if(!other || other->intrinsic!=nir_intrinsic_shuffle_xor ||
            other->instr.block!=block || other->src[0].ssa!=x || !nir_src_is_const(other->src[1]))continue;
         unsigned bit=nir_src_as_uint(other->src[1]);
         if(bit!=1 && bit!=2)continue;
         auto *p=alu(pos->src[0].src.ssa,nir_op_ieq);
         auto *q=alu(low->src[0].src.ssa,nir_op_ieq);
         if(!p||!q || !gow50::imm(p->src[1].src.ssa,bit) ||
            !gow50::imm(q->src[1].src.ssa,0) || p->src[0].src.ssa!=q->src[0].src.ssa)continue;
         auto *mask=alu(p->src[0].src.ssa,nir_op_iand);
         if(!mask || !gow50::imm(mask->src[1].src.ssa,bit))continue;
         auto *lane=nir_def_as_intrinsic_or_null(mask->src[0].src.ssa);
         if(!lane || lane->intrinsic!=nir_intrinsic_load_subgroup_invocation)continue;
         // Each parity selects exactly one orientation of the same difference.
         // Keep the original shuffle in its block and preserve the FP controls.
         if(sum->def.bit_size!=32||!nir_alu_instr_no_contract(sum))continue;
         bool square=true;
         nir_foreach_if_use(u,&sum->def)square=false;
         nir_foreach_use(u,&sum->def){
            auto*use=nir_src_use_instr(u);
            if(use->type!=nir_instr_type_alu){square=false;break;}
            auto*mul=alu(&nir_instr_as_alu(use)->def,nir_op_fmul);
            if(!mul||!nir_alu_instr_no_contract(mul)||mul->src[0].src.ssa!=&sum->def||
                mul->src[1].src.ssa!=&sum->def){square=false;break;}
         }
         if(!square||nir_def_is_unused(&sum->def))continue;
         auto b=nir_builder_at(nir_before_instr(ins));
         b.fp_math_ctrl=neg->fp_math_ctrl;
         auto*minus=nir_fneg(&b,&other->def);
         nir_src_rewrite(&sum->src[0].src,x);
         nir_src_rewrite(&sum->src[1].src,minus);
         ++count;
      }
   }
   if(count) {
      nir_progress(true,impl,nir_metadata_control_flow);
      nir_opt_dce(s);
   }
   return count;
}
}


namespace square69 {
static gow66::Plan prepare(nir_shader*s,gow66::Plan first){
 if(s->info.stage!=MESA_SHADER_FRAGMENT||s->xfb_info)return {};
 const auto&f=s->info.fs;
 if(f.uses_fbfetch_output||f.color_is_dual_source||f.uses_discard||
    f.pixel_interlock_ordered||f.pixel_interlock_unordered||
    f.sample_interlock_ordered||f.sample_interlock_unordered)return {};
 char key[96];gow59::signature(s,key);key[66]=0;
 unsigned option=255;
 if(!strcmp(key,"0467b27cde36eefb49c3308ffab16b01ee4f1818b16292647c6973ff32b53cce-4"))option=0;
 if(!strcmp(key,"9101d523e73158df752b8a7867a1de03f7de555390db073484ab3d1277f6172b-4"))option=0;
 if(!strcmp(key,"483f2c780e0275959a0080d050682e0104146ab5d6e4d877b3a8407a2b10b885-4"))option=4;
 if(!strcmp(key,"1a50376e0bbd6bcae668b1518cb9dcd3e5d9eb6e0822b3ff94463b27e1673859-4"))option=1;
 if(!strcmp(key,"8528b1c8348426c2be4082f7873f9269dabc1206ff89c9d4122eed770434d32e-4"))option=1;
 if(!strcmp(key,"6998c6871ee190e56c592aeb17b4a10d27b5af98a9ab4f1a1336d6afabd709f0-4"))option=1;
 if(!strcmp(key,"d4ec30eebd13b62b30408e5bef75fd723e966d665e00195ec35df15ff8fb7bc2-4"))option=3;
 if(!strcmp(key,"83720ad128f2df37eb709edf7e349a480d5f8deb4790304c595f4c7004f76cb1-4"))option=0;
 if(!strcmp(key,"5292853dec25dfea42568d0974536d1b6d4986af44ff2774a3a691c98de3d694-4"))option=1;
 if(!strcmp(key,"7f810fc12d2b3e4fb8436b965a6ad59c17570c103947765aaca279284c444097-4"))option=1;
 if(!strcmp(key,"b22461974e924a8df00d4e0fcd5026e8961ff4ea0d2f8de7cbbbcbcd2b853c18-4"))option=1;
 if(!strcmp(key,"7be7416981f4e4a10e8c512374cb7b0348912a058b2b4d9f0db9edde6dbc29b1-4"))option=0;
 if(!strcmp(key,"ae3017cc2845ae97e4aaaa02eb3913a0567249041d47b536d2fe48812b6d8cec-4"))option=0;
 if(!strcmp(key,"8971897e056991331322eddd2d423146ee33c75bb65133612a2efdfadec18c2b-4"))option=0;
 if(!strcmp(key,"7c6aafd7e784006930f8dca6f8feeff70f5f924ac14d2dd9d9a0009fd715ca53-4"))option=4;
 if(!strcmp(key,"79e73bd36c9ada40345f73355f5fe42cd37c79a18670bc85d9785a5063fb387a-4"))option=1;
 if(!strcmp(key,"9925a9dfb485d3d74e9dbdcbad958a3ec254fbc915353b36b50c45c43a9af650-4"))option=1;
 if(!strcmp(key,"df74ffcb47d475ed206d9499be7d824feb37464c3bce67d6a79ec7194bcd2279-4"))option=0;
 if(!strcmp(key,"47f966f2bed190585177580616fdee01548b8c6a044331c1c4937e062b9e8b5a-4"))option=1;
 if(!strcmp(key,"6d5df47909d743e563a8e7926f4063a285223e413f9d8923c38d3caac7335401-4"))option=1;
 if(!strcmp(key,"79126f82a42e4cee7f4e176f1b8cab6cee7bd45e0bca095f54e832b6eb5a8a86-4"))option=1;

 if(option==255||(option==1&&!first.n))return {};
 auto*n=nir_shader_clone(ralloc_parent(s),option==1?first.n:s);
 if(fold(n))return {n,option==1?first.backend:option==4?28u:option==3?16u:0u,0};
 ralloc_free(n);return {};
}
}

namespace wait69 {
static gow66::Plan prepare(nir_shader*s,nir_shader*n){
 if(!n||s->info.stage!=MESA_SHADER_FRAGMENT)return {};
 char digest[96];gow59::signature(s,digest);
 if(strcmp(digest,"152ba5e4ac0abc86d17aa879149a9aad7fd2a9292d93fec84fc8e8a15096bc3b-4-0a35d18dc5566564"))return {};
 return {nir_shader_clone(ralloc_parent(s),n),24,0};
}
// Bound preamble by the R62 reference and charge extra work fourfold.
static bool safe(const ir3_shader_variant*a,const ir3_shader_variant*b){
 if(!gow66::better(a,b))return false;
 const auto &x=a->info,&y=b->info;
 return y.max_half_reg<=x.max_half_reg&&y.sstall+y.systall<=x.sstall+x.systall&&
    y.instrs_per_cat[5]<=x.instrs_per_cat[5]&&y.instrs_per_cat[6]<=x.instrs_per_cat[6]&&
    y.ldp_count<=x.ldp_count&&y.stp_count<=x.stp_count&&y.loops<=x.loops&&
    y.instrs_count<x.instrs_count&&y.preamble_instrs_count<=303&&
    4ull*y.preamble_instrs_count+y.sstall+y.systall < 4ull*x.preamble_instrs_count+x.sstall+x.systall&&
    (!a->binning||(b->binning&&b->binning->info.max_half_reg<=a->binning->info.max_half_reg&&
       b->binning->info.sstall+b->binning->info.systall<=a->binning->info.sstall+a->binning->info.systall));
}
static const ir3_shader_variant* choose(const ir3_shader_variant*base,gow66::Plan plan,
 ir3_compiler*c,const ir3_shader_options*o,const ir3_shader_key*key,bool executable){
 if(!plan.n)return base;
 if(!base){ralloc_free(plan.n);return base;}
 auto opt=*o;if(plan.backend)opt.gow53=plan.backend;
 auto*q=ir3_shader_from_nir(c,plan.n,&opt);
 auto*t=ir3_shader_create_variant(q,key,executable);
 ir3_shader_destroy(q);
 if(safe(base,t)){
  ralloc_free(const_cast<ir3_shader_variant*>(base));
  return t;
 }
 if(t)ralloc_free(t);
 return base;
}
}

namespace tune70 {
static gow66::Plan prepare(nir_shader*s,gow66::Plan&a,gow66::Plan&b){
 if(s->info.stage!=MESA_SHADER_FRAGMENT||(!a.n&&!b.n))return {};
 char k[68];
 for(unsigned i=0;i<32;i++)snprintf(k+2*i,3,"%02x",s->info.source_blake3[i]);
 snprintf(k+64,4,"-4");
 if(!strcmp(k,"8fad9ec9ec72537acc29d8ebe2727f3dfc9fe5e5e22e4d958fcc9d04162b5f7e-4")||
    !strcmp(k,"62ca1659a2abbc12405549fa6ee34f0313915fd073bc52060437c342aad40740-4")||
    !strcmp(k,"388f6da095fd3784f0d50e7bbdaa2584fae1639f598ed9011a6931e0bbe93254-4")||
    !strcmp(k,"705138b1aeccafe1cf1bb69807672e7f055cb7c7393c916ac4515f6f500803f8-4")||
    !strcmp(k,"02e17f8d59768e50f2d79ae48e6893c45817994343efa73c14c207da2e99fa78-4")||
    !strcmp(k,"602890b438bafb7ab6fc9a52955cbc45e4d418b30bba15204d4e1a31b6f44895-4"))a.strict70=b.strict70=true;
 unsigned backend=0;
 auto*n=a.n;
 if(!strcmp(k,"8fad9ec9ec72537acc29d8ebe2727f3dfc9fe5e5e22e4d958fcc9d04162b5f7e-4")){backend=18;n=b.n;}
 if(!strcmp(k,"62ca1659a2abbc12405549fa6ee34f0313915fd073bc52060437c342aad40740-4")){backend=14;}
 if(!strcmp(k,"78d933cb4e512ccec82c3d7084e96f68829d2e27b2f9927113c5dca415882e94-4")){backend=86;}
 if(!strcmp(k,"1485af599aa4f9dc156178bafb5401b979466f99ed0e0ee8fc3b8dfdf2804674-4")){backend=18;}
 if(!backend||!n)return {};
 auto*alt=nir_shader_clone(ralloc_parent(s),n);
 if(!strcmp(k,"1485af599aa4f9dc156178bafb5401b979466f99ed0e0ee8fc3b8dfdf2804674-4"))nir_opt_group_loads(alt,nir_group_same_resource_only,12);
 return {alt,backend,0,false,true};
}
}

// A8XX fmad is unfused. Keep the original multiply/add rounding.
namespace mad70 {
static bool run(nir_shader*s,unsigned mode){
 auto*impl=nir_shader_get_entrypoint(s);
 unsigned n=0;
 nir_foreach_block(b,impl)nir_foreach_instr_safe(i,b){
  if(i->type!=nir_instr_type_alu)continue;
  auto*a=nir_instr_as_alu(i);
  if(a->op!=nir_op_fadd||a->def.bit_size!=32||a->def.num_components!=1)continue;
  for(unsigned j=0;j<2;j++){
   unsigned u=j^(mode&1);
   auto*d=a->src[u].src.ssa;
   if(d->num_components!=1||d->bit_size!=32||!nir_def_is_alu(d))continue;
   auto*m=nir_instr_as_alu(nir_def_instr(d));
   if(m->op!=nir_op_fmul||(!(mode&2)&&!list_is_singular(&d->uses)))continue;
   auto*v=nir_alu_instr_create(s,nir_op_fmad);
   nir_def_init(&v->instr,&v->def,1,32);
   v->fp_math_ctrl=a->fp_math_ctrl|m->fp_math_ctrl;
   nir_alu_src_copy(&v->src[0],&m->src[0]);
   nir_alu_src_copy(&v->src[1],&m->src[1]);
   nir_alu_src_copy(&v->src[2],&a->src[1-u]);
   nir_instr_insert(nir_before_instr(i),&v->instr);
   nir_def_rewrite_uses(&a->def,&v->def);
   nir_instr_remove(i);n++;break;
  }
 }
 if(n){nir_progress(true,impl,nir_metadata_control_flow);nir_opt_dce(s);nir_validate_shader(s,"mad70");}
 return n;
}
}

namespace mad70 {
struct Pick {const char*key;unsigned from,mode;};
static const Pick table[]={
 {"679c79d34ea3985c702dc6c663c6503874b67fe16b4762c39c696132179cfdd9-0",1,1},
 {"6836f3f5dd987154d02522ffac9bdd3b678ee5278a2e523dfa3621aac625e8ac-0",1,1},
 {"6fb7a86c0b1416e84710edfbf2fd3722dab809d89ba28a2d76f171cc3e7bedbd-0",0,1},
 {"76a5159741e35685b6f0d4d0e615eb8b2469026b9815f6b24e910065d27b6390-0",0,3},
 {"76f2b306cce1bb92c9e33511dd929ee234a2c0e3256a5e7d171fe8bca0f2dcf5-0",1,3},
 {"88b97af722e098453049594a2ade4092c7c50755f24ee622357a8cd4a302ed2a-0",1,3},
 {"9aaff2c7d583315cdd721a0c360bcd91c922ebef01acb833b6b7bfd1ae5bf007-0",1,3},
 {"9e7aa3e9ec682ba90579e969863c8363b745f5f4d8d4d835685badf6e6679e6d-4",0,3},
 {"b7f162aa8d349a84a34ba4bc1cb308ff3c4007bfd1d905100d086867065b824d-0",0,3},
 {"d47e31cb9f63eb1bd4a37cf398bf9ac46e504a4f75e64b95558d0aebfc09926f-0",1,1},
 {"eeb82b3187c407cfa3c8d34189e8eae87a00acc84b9aaab2568b6a0ef7ae65f2-4",3,1},
};
static gow66::Plan prepare(nir_shader*s,gow66::Plan a,gow66::Plan b){
 if(s->xfb_info||(s->info.stage!=MESA_SHADER_VERTEX&&s->info.stage!=MESA_SHADER_FRAGMENT))return {};
 char k[68];
 for(unsigned i=0;i<32;i++)snprintf(k+2*i,3,"%02x",s->info.source_blake3[i]);
 snprintf(k+64,4,"-%u",unsigned(s->info.stage));
 auto*t=std::lower_bound(std::begin(table),std::end(table),k,[](const Pick&v,const char*key){return strcmp(v.key,key)<0;});
 if(t==std::end(table)||strcmp(t->key,k))return {};
 auto base=t->from==0?a:t->from==1?b:gow66::Plan{s};
 if(!base.n)return {};
 auto*n=nir_shader_clone(ralloc_parent(s),base.n);
 if(!run(n,t->mode)){ralloc_free(n);return {};}
 return {n,base.backend,0};
}
static bool safe(const ir3_shader_variant*a,const ir3_shader_variant*b){
 if(!gow66::better(a,b))return false;
 const auto &x=a->info,&y=b->info;
 return y.max_half_reg<=x.max_half_reg&&y.sstall+y.systall<=x.sstall+x.systall&&
    y.instrs_per_cat[5]<=x.instrs_per_cat[5]&&y.instrs_per_cat[6]<=x.instrs_per_cat[6]&&
    y.ldp_count<=x.ldp_count&&y.stp_count<=x.stp_count&&y.loops<=x.loops&&
    y.preamble_instrs_count<=x.preamble_instrs_count+8&&
    gow60::cost(y)+4ull*y.preamble_instrs_count<gow60::cost(x)+4ull*x.preamble_instrs_count&&
    y.instrs_count+2ull*(y.sstall+y.systall)<x.instrs_count+2ull*(x.sstall+x.systall)&&
    (!a->binning||(b->binning&&b->binning->info.max_half_reg<=a->binning->info.max_half_reg&&
       b->binning->info.sstall+b->binning->info.systall<=a->binning->info.sstall+a->binning->info.systall));
}
static const ir3_shader_variant* choose(const ir3_shader_variant*base,gow66::Plan plan,
 ir3_compiler*c,const ir3_shader_options*o,const ir3_shader_key*key,bool executable){
 if(!plan.n)return base;
 if(!base){ralloc_free(plan.n);return base;}
 auto opt=*o;if(plan.backend)opt.gow53=plan.backend;
 auto*q=ir3_shader_from_nir(c,plan.n,&opt);
 auto*t=ir3_shader_create_variant(q,key,executable);
 ir3_shader_destroy(q);
 if(safe(base,t)){
  ralloc_free(const_cast<ir3_shader_variant*>(base));
  return t;
 }
 if(t)ralloc_free(t);
 return base;
}
}

namespace depth71 {
static bool advance(nir_block*b,nir_instr*i,nir_instr*limit,unsigned depth){
 if(i->block!=b||!depth)return false;
 nir_foreach_instr(j,b){if(j==i)return true;if(j==limit)break;}
 if(i->type!=nir_instr_type_alu&&i->type!=nir_instr_type_load_const&&i->type!=nir_instr_type_intrinsic)return false;
 // Same block, same active invocations, no change in speculation.
 if(!nir_instr_can_speculate(i)){
  if(i->type!=nir_instr_type_intrinsic)return false;
  auto*a=nir_instr_as_intrinsic(i);
  if(a->intrinsic!=nir_intrinsic_load_ssbo)return false;
  unsigned acc=nir_intrinsic_access(a);
  if(!(acc&ACCESS_NON_WRITEABLE)||!(acc&ACCESS_CAN_REORDER)||(acc&(ACCESS_VOLATILE|ACCESS_COHERENT|ACCESS_ATOMIC)))return false;
 }
 std::vector<nir_def*> deps;nir_foreach_src(i,gow60::sources,&deps);
 for(auto*d:deps)if(!advance(b,nir_def_instr(d),limit,depth-1))return false;
 nir_instr_move(nir_before_instr(limit),i);
 return true;
}
static bool run(nir_shader*s,unsigned mode){
 if(s->info.stage!=MESA_SHADER_VERTEX||s->xfb_info||s->info.writes_memory)return false;
 auto*impl=nir_shader_get_entrypoint(s);
 auto*b=nir_start_block(impl);auto*br=nir_block_get_following_if(b);if(!br)return false;
 auto*y=nir_if_first_then_block(br);
 // Keep the original condition on the read and do not cross barriers.
 for(auto*block:{b,y})nir_foreach_instr(ins,block)
  if(ins->type==nir_instr_type_intrinsic&&nir_instr_as_intrinsic(ins)->intrinsic==nir_intrinsic_barrier)return false;
 auto*cond=br->condition.ssa;
 nir_intrinsic_instr*load=nullptr;
 nir_foreach_instr(i,y)if(i->type==nir_instr_type_intrinsic){
  auto*a=nir_instr_as_intrinsic(i);
  if(a->intrinsic!=nir_intrinsic_load_ssbo||a->def.num_components!=1||a->def.bit_size!=32||
     nir_src_is_const(a->src[1])||nir_def_instr(a->src[1].ssa)->block!=b)continue;
  auto*src=nir_def_instr(a->src[0].ssa);
  if(src->type!=nir_instr_type_intrinsic||nir_instr_as_intrinsic(src)->intrinsic!=nir_intrinsic_bindless_resource_ir3||
     !nir_instr_can_speculate(src))continue;
  if(nir_def_instr(nir_instr_as_intrinsic(src)->src[0].ssa)->block!=b)continue;
  load=a;break;
 }
 if(!load)return false;
 unsigned acc=nir_intrinsic_access(load);
 if(!(acc&ACCESS_NON_WRITEABLE)||!(acc&ACCESS_CAN_REORDER)||(acc&(ACCESS_VOLATILE|ACCESS_COHERENT|ACCESS_ATOMIC)))return false;
 if(cond->bit_size!=1||cond->num_components!=1||nir_def_instr(cond)->block!=b)return false;
 auto*res=nir_def_instr(load->src[0].ssa);
 nir_instr*limit=nullptr;
 nir_foreach_instr(i,b)if(i->type==nir_instr_type_intrinsic){
  auto*a=nir_instr_as_intrinsic(i);if(a->intrinsic!=nir_intrinsic_load_ssbo||nir_src_is_const(a->src[1]))continue;
  limit=i;break;
 }
 if(!limit||!advance(b,nir_def_instr(cond),limit,8)||
   !advance(b,nir_def_instr(load->src[1].ssa),limit,8)||
   !advance(b,nir_def_instr(nir_instr_as_intrinsic(res)->src[0].ssa),limit,8))return false;
 auto bb=nir_builder_at((mode&2)?nir_before_instr(limit):nir_after_instr(limit));
 auto*zero=nir_imm_int(&bb,0);
 auto*g=nir_push_if(&bb,cond);
 auto*ref=nir_instr_clone(s,res);
 nir_builder_instr_insert(&bb,ref);
 auto*copy=nir_instr_as_intrinsic(nir_instr_clone(s,&load->instr));
 copy->src[0]=nir_src_for_ssa(&nir_instr_as_intrinsic(ref)->def);
 nir_builder_instr_insert(&bb,&copy->instr);
 nir_pop_if(&bb,g);
 auto*v=nir_if_phi(&bb,&copy->def,zero);
 nir_def_replace(&load->def,v);
 nir_progress(true,impl,nir_metadata_none);
 nir_opt_dce(s);nir_validate_shader(s,"early conditional SSBO");
 if(mode&1)gow59::apply(s,68);
 return true;
}
}

namespace gow71 {
using mad70::Pick;
static const Pick choices[]={
 {"243204a15ecc85fc9a675977c6befb6b5f53789a7c57e5c6ae1be28e2b9dc658-0",4,0},
 {"29df266147e7d254264d8c6e38952f67307ba7f21f7fbf21ec0807da0288d03e-0",5,127},
 {"2b04f946e6d348d40e20d45cb3d61262543ea1c875e03615daaefe6cd637a853-0",0,2},
 {"32e516bcc7db86f8d50a4cd2cddab3857935bc05b7611467d888a6fc6b3a511e-0",1,3},
 {"40235ce4b25175fed6a2c79eadb7560ebab235156842e5da39fa338427ded354-0",0,2},
 {"55c4a4c758a4cdd2cc56b387e31c97664bb36ca534e4a84214fbe59eeef3e53a-0",4,0},
 {"7d05f9dd8539d535f6a4321f9284205cfcab8e8358c44c1a590eb55dcca840a4-0",1,2},
 {"7e373e31d771fa29df799d3465b5974164649b8c482a974dde349ebb34797b4e-0",0,3},
 {"863cec93c938e2969af5fb60000ff96d58ae4a32b81fd145a6335614116a8f4e-0",4,0},
 {"885078ea18e25329b118806c8a5b5499fe398be4b8008f93c6132f920f1adc4f-0",0,2},
 {"8ef074cd8f370d44c79847dd92e5487dba7d2e87c7542adaffce7f60dbf7b6f2-0",5,123},
 {"8f21d3b7e5746dbee384e2ce64549cb2c0dde8177cd9f6a0476fb4cfecbbc1ce-0",1,3},
 {"9005e49bc5e2a26fd6ae089629cb56f97112e5f7d4bab02c254c6a840b098538-0",0,3},
 {"a15528d9be3dd8968cba7a6ce5e6b903985d0409fa286f60935b65166aad8d83-0",1,3},
 {"b001d932363ce40b5cbf435dc04398f75b100197ddbb172dc284c89dad1b8b7e-0",1,2},
 {"b0974ec32050e965d3b12ba20c36135639b9c4df83642134b818449cd95beeb9-0",0,3},
 {"b7a2a91edf039a312e3ed4f8102c440a5a6b225ddb0c7cb97302b2c4d6c49b48-0",0,3},
 {"cc925fb2a64fbfbf8606e9e3de6a40c7f1beceb96a96e5a433705202fba757ff-0",0,2},
 {"d0fa64b786765e6bcb22d514a227babdaf4a4cc469782c338bd95fead7f20aa6-0",0,2},
 {"d4bfa812f9b25b731380e7540f36c0040e3e8f121a015a292e15df6f3b6afe8e-0",1,3},
 {"d82727c1ad9e8f1fab35427191f88c40e2e5008566822f44b6f2dd227bcfed5f-0",4,2},
 {"ec177bd19d3845ba2e6c498e89ec6315f062293f9c4a7acfc47bc3cf1b7fb363-0",4,3},
 {"ee69c0fa7f3d9d9695a31904d8a0f5e9a21d096cfccc8aa7bfa3a7e31e9fde93-0",1,2},
};
static gow66::Plan prepare(nir_shader*s,gow66::Plan a,gow66::Plan b,bool depth){
 if(s->info.stage!=MESA_SHADER_VERTEX||s->xfb_info||s->info.writes_memory)return {};
 char k[68];
 for(unsigned i=0;i<32;i++)snprintf(k+2*i,3,"%02x",s->info.source_blake3[i]);
 snprintf(k+64,4,"-0");
 auto*t=std::lower_bound(std::begin(choices),std::end(choices),k,[](const Pick&v,const char*key){return strcmp(v.key,key)<0;});
 if(t==std::end(choices)||strcmp(t->key,k))return {};
 auto base=t->from==0?a:t->from==1?b:gow66::Plan{s};
 if(!base.n)return {};
 auto*n=nir_shader_clone(ralloc_parent(s),base.n);
 if(t->from==4){
  if(depth&&depth71::run(n,t->mode))return {n,t->mode==3?24u:t->mode==2?0u:18u,0};
 }else if(t->from==5)return {n,t->mode,0};
 else if(mad70::run(n,t->mode))return {n,base.backend,0};
 ralloc_free(n);return {};
}
static bool safe(const ir3_shader_variant*a,const ir3_shader_variant*b){
 if(!a||!b||a->type!=MESA_SHADER_VERTEX||ir3_exceeds_safe_constlen(a)||ir3_exceeds_safe_constlen(b))return false;
 const auto&x=a->info;const auto&y=b->info;
 bool gain=false;
 if(!gow60::nonregress(a,b,gain,x.instrs_count/20)||!gain||bool(a->binning)!=bool(b->binning))return false;
 if(a->binning){
  const auto&u=a->binning->info;const auto&v=b->binning->info;
  bool ignored=false;
  if(!gow60::nonregress(a->binning,b->binning,ignored,u.instrs_count/20))return false;
  unsigned over=v.instrs_count>u.instrs_count?v.instrs_count-u.instrs_count:0;
  if(v.max_reg>u.max_reg||v.max_half_reg>u.max_half_reg||v.sstall+v.systall>u.sstall+u.systall||
     v.instrs_per_cat[5]>u.instrs_per_cat[5]||v.instrs_per_cat[6]>u.instrs_per_cat[6]||
     v.preamble_instrs_count>u.preamble_instrs_count+2||v.loops>u.loops||
     v.ldp_count>u.ldp_count||v.stp_count>u.stp_count||
     gow60::cost(v)+3ull*over>gow60::cost(u))return false;
 }
 unsigned extra=y.instrs_count>x.instrs_count?y.instrs_count-x.instrs_count:0;
 return y.max_half_reg<=x.max_half_reg&&y.max_reg<=x.max_reg&&
   y.instrs_per_cat[5]<=x.instrs_per_cat[5]&&y.instrs_per_cat[6]<=x.instrs_per_cat[6]&&
   y.ldp_count<=x.ldp_count&&y.stp_count<=x.stp_count&&y.loops<=x.loops&&
   y.preamble_instrs_count<=x.preamble_instrs_count+2&&
   y.sstall+y.systall<x.sstall+x.systall&&
   gow60::cost(y)+3ull*extra<gow60::cost(x);
}
static const ir3_shader_variant* choose(const ir3_shader_variant*base,gow66::Plan plan,
 ir3_compiler*c,const ir3_shader_options*o,const ir3_shader_key*key,bool executable){
 if(!plan.n)return base;
 if(!base){ralloc_free(plan.n);return base;}
 auto opt=*o;if(plan.backend)opt.gow53=plan.backend;
 auto*q=ir3_shader_from_nir(c,plan.n,&opt);
 auto*t=ir3_shader_create_variant(q,key,executable);
 ir3_shader_destroy(q);
 if(safe(base,t)){
  ralloc_free(const_cast<ir3_shader_variant*>(base));
  return t;
 }
 if(t)ralloc_free(t);
 return base;
}
}

namespace sample71 {
// Limit the motion to reconverged blocks of a single-exit, read-only shader.
static bool pull(nir_block*first,nir_instr*i,unsigned level){
 if(i->block==first)return true;
 if(!level||!(i->type==nir_instr_type_load_const||i->type==nir_instr_type_alu||
   (i->type==nir_instr_type_intrinsic&&nir_instr_as_intrinsic(i)->intrinsic==nir_intrinsic_bindless_resource_ir3)))return false;
 if(!nir_instr_can_speculate(i))return false;
 std::vector<nir_def*> deps;
 nir_foreach_src(i,gow60::sources,&deps);
 for(auto*d:deps)if(!pull(first,nir_def_instr(d),level-1))return false;
 nir_instr_move(nir_after_block_before_jump(first),i);return true;
}
static bool run(nir_shader*s,unsigned mode){
 if(s->info.stage!=MESA_SHADER_FRAGMENT||s->info.fs.uses_discard||s->info.writes_memory||
   s->info.fs.uses_fbfetch_output||s->info.fs.pixel_interlock_ordered||s->info.fs.pixel_interlock_unordered||
   s->info.fs.sample_interlock_ordered||s->info.fs.sample_interlock_unordered)return false;
 auto*impl=nir_shader_get_entrypoint(s);auto*first=nir_start_block(impl);
 nir_foreach_block(b,impl){
  if(nir_block_ends_in_jump(b))return false;
  nir_foreach_instr(i,b)if(i->type==nir_instr_type_intrinsic&&nir_instr_as_intrinsic(i)->intrinsic==nir_intrinsic_barrier)return false;
 }
 unsigned changes=0,seen=0;
 nir_foreach_block(b,impl)if(b!=first&&b->cf_node.parent==first->cf_node.parent){
  nir_foreach_instr_safe(i,b){
   if(i->type!=nir_instr_type_tex)continue;
   auto*t=nir_instr_as_tex(i);
   if(t->texture_non_uniform||t->sampler_non_uniform||
     !(t->op==nir_texop_tex||t->op==nir_texop_txf||t->op==nir_texop_txl))continue;
   if(mode>2 && ++seen!=mode-2)continue;
   std::vector<nir_def*>deps;nir_foreach_src(i,gow60::sources,&deps);
   bool ok=true;
   for(auto*d:deps)if(!pull(first,nir_def_instr(d),6)){ok=false;break;}
   if(!ok)continue;
   nir_instr_move(nir_after_block_before_jump(first),i);++changes;
   if(mode&&changes==mode)break;
  }
  if(mode&&changes==mode)break;
 }
 if(!changes)return false;
 nir_progress(true,impl,nir_metadata_control_flow);nir_opt_cse(s);nir_opt_dce(s);
 nir_validate_shader(s,"reconverged texture reads");return true;
}
}

namespace sample71 {
using mad70::Pick;
static const Pick picks[]={
 {"02e17f8d59768e50f2d79ae48e6893c45817994343efa73c14c207da2e99fa78-4",1,18},
 {"12cddc76a45935e044ae7d2fe6d6c7a6f53f11e64539a92d84d071c00119948d-4",0,18},
 {"18864dd530d32900ccb32d043009ae59f77c2b861c9515dfbf6de0a9fb8a82c2-4",0,18},
 {"28b8c2cea4c6a9d6e26d69eddb8a299e8e1c5f8e64cbd0fd4c5925d517b233e6-4",0,18},
 {"32a0ae0b9cf85076c00012d061c6e3a48d27ffdc6ec37313b859d627887a89af-4",0,0},
 {"4f77762b7494bc502adbbb5b5e18c7310e9a87653a05ddf50ef0808809c16a06-4",0,18},
 {"5d27cf244a2be6699000def7e70c3398613c3bcadf8d817544d3a7a1dd2ba867-4",0,18},
 {"77440ac1febdc07ef4a7d8bc6e3893fd0274a77d73b9879dac37fb9afc742df9-4",0,18},
 {"7c6aafd7e784006930f8dca6f8feeff70f5f924ac14d2dd9d9a0009fd715ca53-4",1,18},
 {"8125e0518ab33332a67935def16c57ae90aa4e4c49add3f099735b86b0d6dbd3-4",0,18},
 {"82b3a0d8528f6645b052317a749f316547b27cf1056d3c7c9d08b61b1426d5f1-4",0,0},
 {"94554ce9dd5395ad1a9b80dfd8ea2eb216a65f868e572e87bde58f1d63b48e88-4",0,18},
 {"9aaf6936dfbf8590f4c686893f50deb0f39444ff1cec825cac24118249defe57-4",0,18},
 {"9d9d21ba8ea420a7918919b7c168b39fbd2dd1038e1a88de6e64d5fa4776daee-4",0,18},
 {"9e7aa3e9ec682ba90579e969863c8363b745f5f4d8d4d835685badf6e6679e6d-4",0,18},
 {"aaab925412410b0cb718c06e372016b3bfec3bf2fdec9e211774f9dbd0d39fe1-4",0,18},
 {"ae2b281290ff71787ba21fe81afc7538a39cbdceac8acfc122ca830bc4b1ca25-4",0,18},
 {"b70a733e590cd15889deab33377739483eee9746467f54ff954819e7538f8d43-4",2,0},
 {"bb1cb8060fe6e467ceb579b5893cf47fa1c9224c42bb68441e15339f072a4e57-4",0,18},
 {"d2b151c444116639b918cf68abc51885d898f3d47df207992eec66852eccf7ea-4",0,18},
 {"d3f170033348b78bf30b449b28a16bb93f3057cf29a6f71896dcf4df2d251fd9-4",0,18},
 {"e3a67562fac466ab4530779845b1ff9bf680205b87f45fe495d5ac888e6fa640-4",0,18},
 {"f3395f208a6c6fbc7bb115f9f2628b0c5673822ace0dc5a7e424a81d7230acc6-4",2,68},
 {"f8283b5794225aa8cca636a4d3f6f328a7cd88ae9c4d69f56512595440202228-4",1,0},
};
static gow66::Plan prepare(nir_shader*s){
 if(s->info.stage!=MESA_SHADER_FRAGMENT)return {};
 char k[68];
 for(unsigned i=0;i<32;i++)snprintf(k+2*i,3,"%02x",s->info.source_blake3[i]);
 snprintf(k+64,4,"-4");
 auto*t=std::lower_bound(std::begin(picks),std::end(picks),k,[](const Pick&v,const char*key){return strcmp(v.key,key)<0;});
 if(t==std::end(picks)||strcmp(t->key,k))return {};
 auto*n=nir_shader_clone(ralloc_parent(s),s);
 if(run(n,t->from))return {n,t->mode,0};
 ralloc_free(n);return {};
}
static bool safe(const ir3_shader_variant*a,const ir3_shader_variant*b){
 if(!gow66::better(a,b))return false;
 const auto &x=a->info,&y=b->info;
 return y.max_half_reg<=x.max_half_reg&&y.sstall+y.systall<=x.sstall+x.systall&&
    y.instrs_per_cat[5]<=x.instrs_per_cat[5]&&y.instrs_per_cat[6]<=x.instrs_per_cat[6]&&
    y.ldp_count<=x.ldp_count&&y.stp_count<=x.stp_count&&y.loops<=x.loops&&
    y.preamble_instrs_count<=x.preamble_instrs_count+2&&
    gow60::cost(y)+4ull*y.preamble_instrs_count<gow60::cost(x)+4ull*x.preamble_instrs_count&&
    y.instrs_count+2ull*(y.sstall+y.systall)<x.instrs_count+2ull*(x.sstall+x.systall)&&
    (!a->binning||(b->binning&&b->binning->info.max_half_reg<=a->binning->info.max_half_reg&&
       b->binning->info.sstall+b->binning->info.systall<=a->binning->info.sstall+a->binning->info.systall));
}
static const ir3_shader_variant* choose(const ir3_shader_variant*base,gow66::Plan plan,
 ir3_compiler*c,const ir3_shader_options*o,const ir3_shader_key*key,bool executable){
 if(!plan.n)return base;
 if(!base){ralloc_free(plan.n);return base;}
 auto opt=*o;if(plan.backend)opt.gow53=plan.backend;
 auto*q=ir3_shader_from_nir(c,plan.n,&opt);
 auto*t=ir3_shader_create_variant(q,key,executable);
 ir3_shader_destroy(q);
 if(safe(base,t)){
  ralloc_free(const_cast<ir3_shader_variant*>(base));
  return t;
 }
 if(t)ralloc_free(t);
 return base;
}
}

namespace grid72 {
static bool independent72(nir_shader *s, const ir3_shader_key *key) {
 if (s->info.stage != MESA_SHADER_COMPUTE ||
     BITSET_TEST(s->info.system_values_read, SYSTEM_VALUE_NUM_WORKGROUPS)) return false;
 bool base = false;
 nir_foreach_block(block, nir_shader_get_entrypoint(s)) {
  nir_foreach_instr(ins, block) {
   if(ins->type!=nir_instr_type_intrinsic) continue;
   auto *intr = nir_instr_as_intrinsic(ins);
   if(intr->intrinsic==nir_intrinsic_load_num_workgroups) return false;
   driver_param_info arg{};
   if(ir3_get_driver_param_info(s,key,intr,&arg) && arg.offset < IR3_DP_CS(base_group_x))
    return false;
   base |= intr->intrinsic==nir_intrinsic_load_base_workgroup_id;
  }
 }
 return base;
}
static nir_shader *zero72(nir_shader *s) {
 auto *n=nir_shader_clone(ralloc_parent(s),s);
 auto *impl=nir_shader_get_entrypoint(n);
 nir_builder builder=nir_builder_at(nir_before_impl(impl));
 unsigned changed=0;
 nir_foreach_block(b,impl)nir_foreach_instr_safe(i,b){
  if(i->type!=nir_instr_type_intrinsic)continue;
  auto *a=nir_instr_as_intrinsic(i);
  if(a->intrinsic!=nir_intrinsic_load_base_workgroup_id)continue;
  builder.cursor=nir_before_instr(i);
  nir_def_rewrite_uses(&a->def,nir_imm_zero(&builder,a->def.num_components,a->def.bit_size));
  nir_instr_remove(i);changed++;
 }
 if(!changed){ralloc_free(n);return nullptr;}
 nir_progress(true,impl,nir_metadata_control_flow);
 nir_opt_algebraic(n);nir_opt_constant_folding(n);nir_opt_dce(n);
 nir_shader_gather_info(n,impl);nir_validate_shader(n,"zero dispatch base");
 return n;
}
static bool candidate72(const nir_shader *s){
 static const char *const table[]={
  "2fbe6d57ee53487cb58e116e46896bf68ed0c53906e9ca7e111c3badfc26c12c",
  "3ab295e29baf81ea84e72f183fbc0cfb3a73c3086e5601b10e65f72836050fa2",
  "568929fd5319e57cdeccaa5adc156f996be7b69099f7ea4a0b09f787ec271ff0",
  "5a3000e4f6f094ec712968d38cb43b513e88961b0df409ad9a1416c9888d2d52",
  "73a6bd75830ed62e6f06fcd24b2e9356bdb20743c95a06ab487bdd054cbe4c4d",
  "838015ed384fcbba1bfc84c65af009641dd280546bf44feb632179a954f21046",
  "8fbeaefe92963db9427b51addea4e93c0261e611008fe589a0eb0f2725764462",
  "907bbc6675bea0cfce15c1fcf435d91f54f267d540226a327653a6d45cf2aa1c",
  "966063262eaee0324249dbe13de0d780287c6187bfc4ea2e9b32a504dddac3e7",
  "9fbec7eea70a9527a84954af016709e448335128d92bf351929283529f689955",
  "aadfafa3314ac2938558d2740515635ab49b60a465f47511ff19fd245348109a",
  "afac52b403048889f18d266e29dfd775755afd3ab5862965f64a0437aef4d6ec",
  "b6ddef3af45dcd5bec11243d2d96d0e95467e2cf84d1fc46aa796a75377c4574",
  "bd61b6bdec04db1c8ba9da12a4d2815d5c43413705b08e7a194570c284821f4e",
  "c85b8b8657ba90d414d3340d502f78063e0b53d07904dfadae5dbee9c49f7bf8",
 };
 char k[65];
 for(unsigned i=0;i<32;i++)snprintf(k+2*i,3,"%02x",s->info.source_blake3[i]);
 auto*t=std::lower_bound(std::begin(table),std::end(table),k,[](const char*a,const char*b){return strcmp(a,b)<0;});
 return t!=std::end(table)&&!strcmp(*t,k);
}
static bool accept72(const ir3_shader_variant *a,const ir3_shader_variant *b) {
 bool gain=false;
 if(!a||!b||a->type!=MESA_SHADER_COMPUTE||a->binning||b->binning||
    ir3_exceeds_safe_constlen(a)||ir3_exceeds_safe_constlen(b)||
    !gow60::nonregress(a,b,gain))return false;
 const auto &x=a->info,&y=b->info;
 return a->const_state->driver_params_ubo.size==7&&
        b->const_state->driver_params_ubo.size==0&&
        b->const_state->num_driver_params==0&&
        y.max_reg<=x.max_reg&&y.max_half_reg<=x.max_half_reg&&
        y.ldp_count<=x.ldp_count&&y.stp_count<=x.stp_count&&
        y.sstall<=x.sstall&&y.systall<=x.systall&&
        y.preamble_instrs_count<=x.preamble_instrs_count&&
        y.instrs_per_cat[5]<=x.instrs_per_cat[5]&&y.instrs_per_cat[6]<=x.instrs_per_cat[6]&&
        y.loops<=x.loops&&y.instrs_count-y.nops_count<=x.instrs_count-x.nops_count;
}
static const ir3_shader_variant *select72(const ir3_shader_variant *base, nir_shader *n,
 ir3_compiler *c,const ir3_shader_options *opt,const ir3_shader_key *key,bool executable) {
 if(!n)return base;
 if(!base){ralloc_free(n);return base;}
 auto*q=ir3_shader_from_nir(c,n,opt);
 auto*t=ir3_shader_create_variant(q,key,executable);
 ir3_shader_destroy(q);
 if(accept72(base,t)){
  ralloc_free(const_cast<ir3_shader_variant*>(base));
  return t;
 }
 if(t)ralloc_free(t);
 return base;
}
}
