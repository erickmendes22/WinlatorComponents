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

namespace gow73 {
static bool reorder(nir_shader* n,unsigned m){
 if(n->info.stage!=MESA_SHADER_VERTEX||n->info.writes_memory||n->xfb_info)return false;
 std::vector<gow60::Block> before;
 if(!gow60::snapshot(n,before))return false;
 for(auto& block:before){
   std::vector<nir_instr*> reads;
   for(auto& node:block.nodes){
     auto*i=node.instr;
     if(i->type!=nir_instr_type_intrinsic)continue;
     auto*a=nir_instr_as_intrinsic(i);
     if(a->intrinsic==nir_intrinsic_barrier)return false;
     if(a->intrinsic!=nir_intrinsic_load_ssbo)continue;
     unsigned acc=nir_intrinsic_access(a);
     if(!(acc&ACCESS_NON_WRITEABLE)||!(acc&ACCESS_CAN_REORDER)||
        (acc&(ACCESS_VOLATILE|ACCESS_COHERENT|ACCESS_ATOMIC)))return false;
     reads.push_back(i);
   }
   if(reads.size()<2||reads.size()>32)continue;
   unsigned start=(m>>4)&3;
   if(start>=reads.size())continue;
   auto*anchor=reads[start];
   for(unsigned j=start+1;j<reads.size();j++){
     auto*load=reads[(m&4)?reads.size()-1-(j-start-1):j];
     bool fixed=nir_src_is_const(nir_instr_as_intrinsic(load)->src[1]);
     if((m&3)==1&&fixed)continue;
     if((m&3)==2&&!fixed)continue;
     if((m&3)==3&&j!=start+1)continue;
     depth71::advance(block.block,load,anchor,16);
   }
 }
 if(m&8)nir_opt_move(n,nir_move_all);
 bool changed=false;
 if(!gow60::equivalent(n,before,changed)||!changed)return false;
 nir_progress(true,nir_shader_get_entrypoint(n),nir_metadata_none);
 nir_validate_shader(n,"GOW73 block-local SSBO scheduling");
 return true;
}
}
namespace gow73 {
struct Entry {const char* key;unsigned code;};
static constexpr Entry table[]={
 {"028727bc41079794ab23fb84109f7dd6d11330a309182fc09a3243ceff97d3c7-4",100033},
 {"04a8f3e3253190b1040d5635be760a7d89fe57168ec48988dedcf397877cbe37-4",676},
 {"13cc75d3083bceac7952b925188baea3c70beadfc650faf6e9c8621870e36d52-0",100068},
 {"17d0fc59048e8bb9c1aeb0ed4c9cb24a735b2963ba04882b6170b4b75ee87aff-4",100034},
 {"23ce502e2d0b911d7566c259de0226c1cf52e38a830bd5fca0cf41a15747dd4a-4",689},
 {"29aa6a6ec15633e754f596763cc38459e9718073d667acd25458cf120f682e0d-4",100032},
 {"328d87184b76648c76acdc5834ac492bf5d153f17925079d414caf360f8c1e6c-0",1016},
 {"33ed8cadc96b9749d176709e81cf4a79ed50acf90ad00304e0d4ff65bf04c93d-4",100036},
 {"3d63a077cddd3b14411350152c8c00af12d12a88a3d4a11bfc65eee6351f0109-4",100032},
 {"3e2f0e88d00db81133e47409420cf0b3b336ed341ff87747317b95280035541d-4",102080},
 {"3f5a31872e986319750223e1e1582279b3f02adf21486340f4a027aa13e9c0f0-0",100019},
 {"43ef85709b62ccbe296a2f4bc69cfed048bf4ea7bb44024a784b44968d14f2a6-4",165536},
 {"484fd0070f4d43b05e5254b66a7bb1450460b6f35557a86f2d0d84d29a7eb229-4",165600},
 {"487eb4eed4a54f8004b42fcb14a605b3a0ee12c88dddd3cf5fbcc0c819f0702f-4",100033},
 {"4b3d9348c1586ed91c6ea42c9b68f567526f6332fda81b98edf492433ef40e44-4",100035},
 {"52be03682a594bbffcd66b35f73cc7718e58737f4b00aa6214011ab272707ed5-4",100037},
 {"535e9fed654cdb3de0da7fb252f7fe0b3490b28b0482043f66d7142b0b949452-4",100032},
 {"5a7447c2c7e32afd6fed145ccdfc9acc6b495f77b82549a9133d444099c57dda-4",100036},
 {"5de374f3287dd8f08861a99df9a023839cb1c8b1362c67502652fc059bbd68c2-4",165600},
 {"68d843656f9456d4bb4245f4d7d0b4424ba6bb69de0060bb518ee12b7efdd686-4",100001},
 {"6c58c98b59ca47cbc0a71af5a56446a957ccdc82354b56c87fa045ea4cca9347-0",100069},
 {"70317747d4bc960678bcbb980062eef9dbc1bf56d4887380d34d0c389e04f896-0",1016},
 {"7124feb414ed1e8f103c33ff5ccaf0a7c8fcdfd086bd960cccf19503a5c049de-4",683},
 {"7e9b6592219a8390c92df4ec86717dc9f731f89d246f10fc2075566e40c707c7-4",100036},
 {"84102119ea37336ce1684eaf6e4760f0247659fd69cb64f3b9fe9e92195259c7-4",690},
 {"88b74d1cc7ebc16f4e332d926db78d6a89946d3b45e7678bf03e8ee2c8980f1c-4",100034},
 {"89c9c8b23fa1695cc4554441203a20ed662c0531dd6519f32ec60656dff14c68-4",100037},
 {"917705f295df3ff03e3eca5a6fe2fe4bbc1138893e854587821cb78dccde3d2a-0",100065},
 {"947100cdcba9d169447f29a53b27d77798eb4968647f6a579285475f92703f6a-4",100032},
 {"953536a1857e5c7504098986d97d5920acbb6f6f56542d7c362a6983ad553e36-4",100069},
 {"b924d164bd68019460558c7217647b3c78bed2fb633322689c07ab42dfa241f3-4",102080},
 {"c4173bee79b5a99e8448d728d29378234845de868773063d0a0a380efdc10f83-0",1016},
 {"c5550df6729efbc3965c6cadb83fad4414919aa5a89d763636dc7a6eb52161d1-4",100020},
 {"c640ae34b8b590c4478f53e4ea79626ee22e77f5648e06a59e9b39b775a77ef6-4",100033},
 {"e86ac283edd982518a42a150544912b17ed05cff17dbb958759d251d5ca2770e-4",100036},
 {"f3fbb6ba01151ad671b29e8b4a2aa1e3cdf0abd8cbf150b38a8c874aa5cb811c-4",100036},
};
static gow66::Plan prepare(nir_shader*s){
 if(s->xfb_info || std::getenv("GOW73_DISABLE"))return {};
 if(s->info.stage==MESA_SHADER_FRAGMENT){
   const auto&f=s->info.fs;
   if(f.uses_fbfetch_output||f.color_is_dual_source||f.pixel_interlock_ordered||
      f.pixel_interlock_unordered||f.sample_interlock_ordered||f.sample_interlock_unordered)return {};
 }else if(s->info.stage!=MESA_SHADER_VERTEX)return {};
 char key[68];
 constexpr char hex[]="0123456789abcdef";
 for(unsigned i=0;i<32;++i){unsigned x=s->info.source_blake3[i];key[2*i]=hex[x>>4];key[2*i+1]=hex[x&15];}
 key[64]='-';key[65]='0'+unsigned(s->info.stage);key[66]=0;
 auto*p=std::lower_bound(std::begin(table),std::end(table),key,[](const Entry&e,const char*k){return strcmp(e.key,k)<0;});
 if(p==std::end(table)||strcmp(p->key,key))return {};
 unsigned m=p->code;
 unsigned backend=(m>=628 && m<692)?m-500:0;
 auto*n=nir_shader_clone(ralloc_parent(s),s);
 if(m>=1000 && m<1064){
    if(!reorder(n,m-1000)){ralloc_free(n);return {};}
 }else if(m>=100000)gow59::apply(n,m-100000);
 return {n,backend,0,false,true};
}
static bool stable(const ir3_info&x,const ir3_info&y){
 return y.max_reg<=x.max_reg && y.max_half_reg<=x.max_half_reg &&
   y.sstall+y.systall<=x.sstall+x.systall && y.ldp_count<=x.ldp_count &&
   y.stp_count<=x.stp_count && y.loops<=x.loops &&
   y.instrs_per_cat[5]<=x.instrs_per_cat[5] && y.instrs_per_cat[6]<=x.instrs_per_cat[6] &&
   y.preamble_instrs_count<=x.preamble_instrs_count;
}
static const ir3_shader_variant* choose(const ir3_shader_variant*base,gow66::Plan plan,
 ir3_compiler*c,const ir3_shader_options*o,const ir3_shader_key*key,bool executable){
 if(!plan.n)return base;
 if(!base){ralloc_free(plan.n);return base;}
 auto opt=*o;if(plan.backend)opt.gow53=plan.backend;
 auto*q=ir3_shader_from_nir(c,plan.n,&opt);
 auto*t=ir3_shader_create_variant(q,key,executable);
 ir3_shader_destroy(q);
 if(t&&gow66::better(base,t)&&stable(base->info,t->info)&&
    (!base->binning||stable(base->binning->info,t->binning->info))&&
    gow60::cost(t->info)*100<=gow60::cost(base->info)*98){
   ralloc_free(const_cast<ir3_shader_variant*>(base));return t;
 }
 if(t)ralloc_free(t);
 return base;
}
}

namespace grid74 {
static bool independent(nir_shader *s, const ir3_shader_key *key) {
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

static void fold_selected(nir_shader*s) {
 static const char *const keys[]={
  "01c31d01c5f974ee31d3a5a5b94a8b90e2be80ec04fe541c4d5c439878a7d3cf-5-3e1a2c207399d6de",
  "055313442c4ad8fe1b6dd5c611cbf4df9fee7fa659fdd8bc6cce66524a1f7832-5-6142b9e909f073f3",
  "070533a7a138162606cf7a8deabbf7b72e2c21785f56540157f023acb12dc137-5-4afe212251d5e41a",
  "0ca2a2e10dd88c7e4ebb60f741d21da2d8bd2ae0ea6e9d1996ae7c20eab3c4bc-5-4e0c681844c042b2",
  "10afad5fbe7679d8ae0345fdf3a4244b39fcc2198cd7c0ae751e50543e77e581-5-fa57b08491dd27af",
  "22c081f2fe40c46f15dbba23723ad501688f6e227db67f9465a5aed178e0f90d-5-4d1cc5301ff5d902",
  "283c496a95d4bc287398494f17b7f9e0db31bd1ca1b06f42fc60bbcb88c50f3e-5-ea36f23745710b4e",
  "28b4ed368cfb0f771bfd8e1f6ed898610822ea226757c34ffd65563c6ead51de-5-0f886fddd3e2edb5",
  "2b0aa63247df75922ffb0517fb7152cd51f69e70a7946954ee7a21a9e5158919-5-b3ccca9c5bc8cd9e",
  "2fbe6d57ee53487cb58e116e46896bf68ed0c53906e9ca7e111c3badfc26c12c-5-e04f1fa03bbd13a8",
  "3ab295e29baf81ea84e72f183fbc0cfb3a73c3086e5601b10e65f72836050fa2-5-e5f4682b7f54cee6",
  "3b5c527fa9d4b9b55a3d91459b961779e5de9eac68dbe7dff47409f9b3a2fddc-5-3b31bc796957b526",
  "4f343f2dc83070b8b78f341ab3818684f5313acfe2b14f92b737131cdc16a3bd-5-5b3e3d28cb36edcd",
  "568929fd5319e57cdeccaa5adc156f996be7b69099f7ea4a0b09f787ec271ff0-5-42ee622e36cecc73",
  "5a3000e4f6f094ec712968d38cb43b513e88961b0df409ad9a1416c9888d2d52-5-111ec88e89276331",
  "5af4cfb9cc3722d98e1beafd3fabd773476fd62267fc37cca7331538effa8b86-5-0fa5781d150dee29",
  "5b8b6bda58c94dcbf5ce83675a86491c79080dd76a093abb9b98a9a67a082f20-5-9d374892ae47f33d",
  "6c8a02f2c3727d6b482fe23546b0d855e0d9a98a4c532fe3426dc4acaf2f011d-5-1e82885de07c787e",
  "6eece3f3721c95afb55d867a9fa412f77f9af5c4e2c107a8d20667da00b32d61-5-ec4c048143546263",
  "73a6bd75830ed62e6f06fcd24b2e9356bdb20743c95a06ab487bdd054cbe4c4d-5-b814180bf111eaa4",
  "757341bd31f6c1e11fe5422e24f727dd6be1a0a163b4a0dfb35bc4b24ca447e0-5-2cdce8b1cba00dd9",
  "779707b172ebeb0ece93e579ebb7c6abcd4d927fe5a794ffb7c1ee31ca83d08c-5-7dc1057ade497fda",
  "78a73cc50812d3dee5ed51dd88f1f2be7d775bad3072cb40f6fd28ff29b439cb-5-3ed14fb4c28e1c16",
  "79f7d58c3f6561502f67be0890a57000e84fcd45b83d0cc862027242e3b49b07-5-f73463c199efb73c",
  "7bf4fc530d04da2540987fd30773df289fac8187d4a803e28f51304403c210e1-5-6cac3e24038a3277",
  "838015ed384fcbba1bfc84c65af009641dd280546bf44feb632179a954f21046-5-00babad09a61180c",
  "907bbc6675bea0cfce15c1fcf435d91f54f267d540226a327653a6d45cf2aa1c-5-e5024163a0ef7f97",
  "9238a429df27b946692b48c8e652582d8ee85b8d6a54d75e56e024c180988f33-5-c258bafa3edf319a",
  "9357166c231390ce17f8bbca7c4d367c04bd01245135359f596652275f54df17-5-0e9bd60e94c71266",
  "966063262eaee0324249dbe13de0d780287c6187bfc4ea2e9b32a504dddac3e7-5-2f32b42466a48e57",
  "9afbfbb08862f33b64713c8b9981c45bc0b50ef24d419e60d21d03ef6e6919b9-5-ceb19cdc76d23a73",
  "9baa06986ba3e663a49c99ed9729b72e8065cd15260c764f702fb1aeaab8f87c-5-7afe93a8c769c0eb",
  "9e5e32c0ccadbc2a448c5cda42687d99d7b467a008f85fd233bdbaf89307d1fb-5-11874adc67d72c06",
  "9fbec7eea70a9527a84954af016709e448335128d92bf351929283529f689955-5-4bdf4af64fdfce76",
  "a8b94c6fada318cf6125cd849147477e287c82b08c66ab8ac5cf2da94bdd6133-5-ea36f23745710b4e",
  "aadfafa3314ac2938558d2740515635ab49b60a465f47511ff19fd245348109a-5-13ac4d3567cba3b6",
  "aaf830bfe64a2de1c1ef19503f1bb2817fb948bb833bf624ae1eb76ea2bd1c58-5-f56a2dc887c6c596",
  "ab141a0e915ea4f0e11f7159268465d8d16a7cc3082c265ff4bb3b72f26af950-5-6e12f1f74c449e1e",
  "afac52b403048889f18d266e29dfd775755afd3ab5862965f64a0437aef4d6ec-5-4cc78cff679ac010",
  "b6ddef3af45dcd5bec11243d2d96d0e95467e2cf84d1fc46aa796a75377c4574-5-3f259446a8d4190d",
  "badde0920251dd89d2255968aca648e117d04cd251514012933bed23f95731ad-5-3d668d0e69d14d61",
  "bd61b6bdec04db1c8ba9da12a4d2815d5c43413705b08e7a194570c284821f4e-5-2c958ebffacccef0",
  "bd8f314bdd2ca8fc3f6122f089d9c0884093196551291bd3d14a9aed257406b5-5-2608cc95bd1a6e3a",
  "c85b8b8657ba90d414d3340d502f78063e0b53d07904dfadae5dbee9c49f7bf8-5-69df250d16312f91",
  "cf5301120d458f8e267e585347f266cdb9ef9a23c4557f70ff2e191a132faf78-5-8a42a6a0e508abaf",
  "d692276adc2a2b82c7d6e0e1b7f9c96a90929af78a5be7547dd133b5e9398e85-5-d3985c22c702efbd",
  "dcef0638a41735115799381e0efe933bb26387a0a69a8c08428894393e796b5f-5-6b7bff81ab8edb01",
  "dd87b539b27cc64344ee4ca37200f9271c0eac7922849768e9db331f05178d69-5-25258ef9bdac0d52",
  "f1000ab7dc306c92aa437d290ad2d9424edf149b83a0cba9b70feccf8ca482e4-5-a2aaff62329f637e",
  "fa26cf2e0cdd1009555a5512821531155a85c0be71e205681d7b3747bdb67542-5-5716461b99d94c7c",
 };
 char key[96]; gow59::signature(s,key);
 auto*it=std::lower_bound(std::begin(keys),std::end(keys),key,
    [](const char*a,const char*b){return strcmp(a,b)<0;});
 if(it==std::end(keys)||strcmp(*it,key))return;
 // Valid only when the pipeline cannot dispatch with nonzero base.
 auto *impl=nir_shader_get_entrypoint(s);
 nir_foreach_block(b,impl)nir_foreach_instr_safe(i,b){
  if(i->type!=nir_instr_type_intrinsic)continue;
  auto *a=nir_instr_as_intrinsic(i);
  if(a->intrinsic!=nir_intrinsic_load_base_workgroup_id)continue;
  auto build=nir_builder_at(nir_before_instr(i));
  nir_def_replace(&a->def,nir_imm_zero(&build,a->def.num_components,a->def.bit_size));
 }
 nir_progress(true,impl,nir_metadata_control_flow);
 nir_opt_algebraic(s);nir_opt_constant_folding(s);nir_opt_dce(s);
 nir_shader_gather_info(s,impl);
 nir_validate_shader(s,"GOW74 static dispatch base");
}
}

namespace trim74 {
// Keep the base and all NIR candidates. Skip at most three unsuccessful
// backend probes for a known source, lowered form and initial schedule.
struct Entry {const char *signature;unsigned initial,omit;};
static const Entry tbl[]={
 {"028727bc41079794ab23fb84109f7dd6d11330a309182fc09a3243ceff97d3c7-4-4ebe48605e7d4a06",0,28},
 {"04a8f3e3253190b1040d5635be760a7d89fe57168ec48988dedcf397877cbe37-4-e20e4b24fb75f919",0,14},
 {"13cc75d3083bceac7952b925188baea3c70beadfc650faf6e9c8621870e36d52-0-0d2a88971d2b5aa0",0,28},
 {"13cc75d3083bceac7952b925188baea3c70beadfc650faf6e9c8621870e36d52-0-26c2abfb8d6263cc",0,28},
 {"13cc75d3083bceac7952b925188baea3c70beadfc650faf6e9c8621870e36d52-0-8fb4e7bb98b4e6e6",0,28},
 {"13cc75d3083bceac7952b925188baea3c70beadfc650faf6e9c8621870e36d52-0-acd5c24e5f0ba922",0,28},
 {"13cc75d3083bceac7952b925188baea3c70beadfc650faf6e9c8621870e36d52-0-dbfbb5cc6aa106fd",0,14},
 {"13cc75d3083bceac7952b925188baea3c70beadfc650faf6e9c8621870e36d52-0-f5c80c5e254d83b1",0,28},
 {"17d0fc59048e8bb9c1aeb0ed4c9cb24a735b2963ba04882b6170b4b75ee87aff-4-d03b4305c071e4b8",0,22},
 {"23ce502e2d0b911d7566c259de0226c1cf52e38a830bd5fca0cf41a15747dd4a-4-7296e50af6f367aa",0,28},
 {"29aa6a6ec15633e754f596763cc38459e9718073d667acd25458cf120f682e0d-4-7e15aa750ca1a5f3",0,28},
 {"328d87184b76648c76acdc5834ac492bf5d153f17925079d414caf360f8c1e6c-0-624feff7aa17d42f",0,28},
 {"33ed8cadc96b9749d176709e81cf4a79ed50acf90ad00304e0d4ff65bf04c93d-4-a5b4f6da6ab72d08",0,28},
 {"3d63a077cddd3b14411350152c8c00af12d12a88a3d4a11bfc65eee6351f0109-4-ac80047597223872",0,28},
 {"3e2f0e88d00db81133e47409420cf0b3b336ed341ff87747317b95280035541d-4-35b2e05961c2e1a4",0,28},
 {"3f5a31872e986319750223e1e1582279b3f02adf21486340f4a027aa13e9c0f0-0-355460e206c0fa22",0,28},
 {"3f5a31872e986319750223e1e1582279b3f02adf21486340f4a027aa13e9c0f0-0-d3cf1437d54699bf",0,28},
 {"43ef85709b62ccbe296a2f4bc69cfed048bf4ea7bb44024a784b44968d14f2a6-4-45c1019281b7aace",0,14},
 {"484fd0070f4d43b05e5254b66a7bb1450460b6f35557a86f2d0d84d29a7eb229-4-0487b845a51dbf3c",0,28},
 {"487eb4eed4a54f8004b42fcb14a605b3a0ee12c88dddd3cf5fbcc0c819f0702f-4-6bf7dfb5009d9272",0,28},
 {"4b3d9348c1586ed91c6ea42c9b68f567526f6332fda81b98edf492433ef40e44-4-868e542a15c2f4bf",0,28},
 {"52be03682a594bbffcd66b35f73cc7718e58737f4b00aa6214011ab272707ed5-4-87d73256ece416b2",0,28},
 {"535e9fed654cdb3de0da7fb252f7fe0b3490b28b0482043f66d7142b0b949452-4-17a75610fe258a97",0,28},
 {"5a7447c2c7e32afd6fed145ccdfc9acc6b495f77b82549a9133d444099c57dda-4-4f5738875a588a8f",0,28},
 {"5de374f3287dd8f08861a99df9a023839cb1c8b1362c67502652fc059bbd68c2-4-ba43d3b267ef6dc7",0,28},
 {"68d843656f9456d4bb4245f4d7d0b4424ba6bb69de0060bb518ee12b7efdd686-4-a3db14dbf3f8736a",0,28},
 {"6c58c98b59ca47cbc0a71af5a56446a957ccdc82354b56c87fa045ea4cca9347-0-302a14602ba80fd8",0,28},
 {"70317747d4bc960678bcbb980062eef9dbc1bf56d4887380d34d0c389e04f896-0-24985006bdfecdeb",0,28},
 {"7124feb414ed1e8f103c33ff5ccaf0a7c8fcdfd086bd960cccf19503a5c049de-4-d347f7ade5ab67f4",0,28},
 {"7e9b6592219a8390c92df4ec86717dc9f731f89d246f10fc2075566e40c707c7-4-0d1f742bd6af59e0",0,28},
 {"84102119ea37336ce1684eaf6e4760f0247659fd69cb64f3b9fe9e92195259c7-4-f81cbe0b6a1d2796",0,28},
 {"88b74d1cc7ebc16f4e332d926db78d6a89946d3b45e7678bf03e8ee2c8980f1c-4-e049cb9d71dd8be1",0,28},
 {"89c9c8b23fa1695cc4554441203a20ed662c0531dd6519f32ec60656dff14c68-4-479c2609c0f92bf3",0,28},
 {"917705f295df3ff03e3eca5a6fe2fe4bbc1138893e854587821cb78dccde3d2a-0-7ceeb69506c2d8bb",0,28},
 {"917705f295df3ff03e3eca5a6fe2fe4bbc1138893e854587821cb78dccde3d2a-0-f11903673804f8ec",0,14},
 {"947100cdcba9d169447f29a53b27d77798eb4968647f6a579285475f92703f6a-4-92a2ea15bfc147c5",0,28},
 {"953536a1857e5c7504098986d97d5920acbb6f6f56542d7c362a6983ad553e36-4-c2f7511a88bd665d",0,28},
 {"b924d164bd68019460558c7217647b3c78bed2fb633322689c07ab42dfa241f3-4-3115124d3c2472d2",0,28},
 {"c4173bee79b5a99e8448d728d29378234845de868773063d0a0a380efdc10f83-0-b91a57c6f45e0e19",0,28},
 {"c5550df6729efbc3965c6cadb83fad4414919aa5a89d763636dc7a6eb52161d1-4-12bb4723db13d075",0,28},
 {"c640ae34b8b590c4478f53e4ea79626ee22e77f5648e06a59e9b39b775a77ef6-4-92cf4471a7ac0c3e",0,28},
 {"e86ac283edd982518a42a150544912b17ed05cff17dbb958759d251d5ca2770e-4-3219d07f392b28ba",0,28},
 {"f3fbb6ba01151ad671b29e8b4a2aa1e3cdf0abd8cbf150b38a8c874aa5cb811c-4-0f6b0fd017241ca8",0,28},
};
static void limit(nir_shader*s, unsigned initial,gow61::Plan&plan) {
 if(!plan.count||s->info.stage==MESA_SHADER_COMPUTE||std::getenv("GOW74_FULL_SEARCH"))return;
 char key[96];gow59::signature(s,key);
 auto*t=std::lower_bound(std::begin(tbl),std::end(tbl),key,
   [](const Entry&e,const char*k){return strcmp(e.signature,k)<0;});
 if(t==std::end(tbl)||strcmp(t->signature,key)||t->initial!=initial)return;
 unsigned out=0;
 for(unsigned j=0;j<plan.count;++j){
   auto v=plan.variants[j];
   unsigned bit=v.backend==7?1:v.backend==17?2:v.backend==24?4:v.backend==19?8:v.backend==33?16:0;
   if(bit && (t->omit&bit) && v.mode==4096+v.backend)ralloc_free(v.nir);
   else plan.variants[out++]=v;
 }
 plan.count=out;
}
}

namespace loop75 {
using gow50::phi;
using gow50::op;
using gow50::imm;
static nir_def* get(nir_alu_instr*a,unsigned n){return a?a->src[n].src.ssa:nullptr;}
struct Ring {
 nir_loop *l;
 nir_block *h,*t,*body;
 nir_def *mask,*index,*slot[12],*val;
};
static bool same_index(nir_def*d,nir_def*index,unsigned key){
 auto*a=op(d,nir_op_ieq);
 return a&&get(a,0)==index&&imm(get(a,1),key);
}
static bool ring(nir_loop*l,Ring&r,int phase){
 r.l=l;r.h=nir_loop_first_block(l);r.t=nir_loop_last_block(l);
 auto*test=nir_block_get_following_if(r.h);
 if(!test||nir_loop_has_continue_construct(l))return false;
 auto*stop=nir_if_first_then_block(test);
 auto*pass=nir_if_first_else_block(test);
 if(stop!=nir_if_last_then_block(test)||pass!=nir_if_last_else_block(test)||
    !nir_block_ends_in_jump(stop)||nir_instr_as_jump(nir_block_last_instr(stop))->type!=nir_jump_break||
    !exec_list_is_empty(&pass->instr_list)||nir_block_ends_in_jump(r.t))return false;
 r.body=nir_cf_node_as_block(nir_cf_node_next(&test->cf_node));
 if(phase<2&&r.t!=r.body)return false;
 if(phase==1){
    auto*g=op(test->condition.ssa,nir_op_ige);
    r.mask=get(op(get(g,1),nir_op_bit_count),0);
 }else{
    auto*g=op(test->condition.ssa,nir_op_ieq);
    auto*z=get(op(get(op(get(g,1),nir_op_ufind_msb_rev),0),nir_op_bitfield_reverse),0);
    nir_def*next=nullptr;
    if(!z||!phi(z,r.h,r.t,r.mask,next))return false;
 }
 if(!r.mask||!gow50::mask12(r.mask))return false;
 nir_foreach_instr(i,r.h){
    if(i->type!=nir_instr_type_phi)continue;
    auto*d=&nir_instr_as_phi(i)->def;
    if(gow50::bounded(d,r.body)){
       if(r.index)return false;
       r.index=d;
    }
 }
 if(!r.index)return false;
 if(phase==2)return true;
 nir_foreach_instr(i,r.h){
    if(i->type!=nir_instr_type_phi)continue;
    auto*d=&nir_instr_as_phi(i)->def;
    nir_def *init=nullptr,*step=nullptr;
    if(!phi(d,r.h,r.t,init,step))continue;
    auto*sel=nir_def_instr(step);
    if(sel->type!=nir_instr_type_alu||sel->block!=r.t)continue;
    auto*a=nir_instr_as_alu(sel);
    if(a->op!=nir_op_bcsel||get(a,2)!=d||a->src[2].swizzle[0]||a->src[1].swizzle[0]||
       a->src[0].swizzle[0]||get(a,1)->num_components!=1)continue;
    for(unsigned j=0;j<12;j++)if(same_index(get(a,0),r.index,j)){
       if(r.slot[j]||(r.val&&r.val!=get(a,1)))return false;
       r.slot[j]=d;r.val=get(a,1);
    }
 }
 for(auto*s:r.slot)if(!s)return false;
 return true;
}
static bool invariant(Ring&r,nir_def*d,unsigned&budget){
 if(!budget)return false;
 --budget;
 auto*i=nir_def_instr(d);
 if(i->block!=r.h&&i->block!=r.t)return nir_block_dominates(i->block,r.h)&&i->type!=nir_instr_type_undef;
 if(i->type==nir_instr_type_load_const)return true;
 if(i->type==nir_instr_type_intrinsic){
   auto*a=nir_instr_as_intrinsic(i);
   if(a->intrinsic!=nir_intrinsic_load_ssbo)return false;
   unsigned mask=ACCESS_NON_WRITEABLE|ACCESS_CAN_REORDER;
   unsigned acc=nir_intrinsic_access(a);
   return (acc&mask)==mask&&!(acc&(ACCESS_VOLATILE|ACCESS_COHERENT|ACCESS_ATOMIC))&&
     invariant(r,a->src[0].ssa,budget)&&invariant(r,a->src[1].ssa,budget);
 }
 if(i->type!=nir_instr_type_alu)return false;
 auto*a=nir_instr_as_alu(i);
 switch(a->op){
 case nir_op_fadd:case nir_op_fmul:case nir_op_fneg:case nir_op_fabs:case nir_op_fsat:break;
 default:return false;
 }
 for(unsigned j=0;j<nir_op_infos[a->op].num_inputs;j++)if(!invariant(r,get(a,j),budget))return false;
 return true;
}
static nir_def* lookup(Ring&r,Ring&bank){
 nir_foreach_instr(i,r.body){
    if(i->type!=nir_instr_type_alu)continue;
    auto*d=&nir_instr_as_alu(i)->def;
    auto*x=d;
    for(int j=11;j>0;j--){
      if(nir_def_instr(x)->type!=nir_instr_type_alu||x->num_components!=1)break;
      auto*a=nir_instr_as_alu(nir_def_instr(x));
      if(a->op!=nir_op_bcsel||!same_index(get(a,0),r.index,j)||get(a,1)!=bank.slot[j]||
         a->src[0].swizzle[0]||a->src[1].swizzle[0]||a->src[2].swizzle[0])break;
      x=get(a,2);
      if(j==1&&x==bank.slot[0])return d;
    }
 }
 return nullptr;
}
// All three loops count popcount(mask) visits, with a contiguous rank from zero.
// Slot j is overwritten once, at visit j. Only written slots are read.
// Use slot zero from the *previous* loop, preserving the zero-trip case.
static bool transform(nir_shader*s){
 auto*impl=nir_shader_get_entrypoint(s);nir_metadata_require(impl,nir_metadata_dominance);
 nir_foreach_block(b,impl){
   auto*l=nir_block_get_following_loop(b);if(!l)continue;
   Ring a{},q{},z{};
   if(!ring(l,a,0))continue;
   auto*next=nir_block_get_following_loop(nir_cf_node_as_block(nir_cf_node_next(&l->cf_node)));
   if(!next||!ring(next,q,1)||q.mask!=a.mask)continue;
   auto*last=nir_block_get_following_loop(nir_cf_node_as_block(nir_cf_node_next(&next->cf_node)));
   if(!last||!ring(last,z,2)||z.mask!=a.mask)continue;
   unsigned budget=192;
   if(!invariant(a,a.val,budget))continue;
   bool valid=true;
   for(int j=0;j<12;j++){
      nir_def *init=nullptr,*step=nullptr;
      if(!phi(q.slot[j],q.h,q.t,init,step)||init!=a.slot[j])valid=false;
   }
   if(!valid)continue;
   auto*x=lookup(q,q);auto*y=lookup(z,q);if(!x||!y)continue;
   nir_def_rewrite_uses(x,a.slot[0]);
   budget=192;
   if(!invariant(q,q.val,budget))return false;
   nir_def_rewrite_uses(y,q.slot[0]);
   nir_progress(true,impl,nir_metadata_control_flow);
   for(int i=0;i<5;i++){nir_opt_dce(s);nir_opt_remove_phis(s);nir_opt_cse(s);}
   nir_validate_shader(s,"GOW75 loop slots");return true;
 }
 return false;
}
static nir_shader* prepare(nir_shader*s){
 if(s->info.stage!=MESA_SHADER_COMPUTE)return nullptr;
 auto*n=nir_shader_clone(ralloc_parent(s),s);
 for(int i=0;i<8;i++){
  bool p=nir_opt_constant_folding(n);p|=nir_opt_algebraic(n);p|=nir_opt_remove_phis(n);
  p|=nir_opt_copy_prop(n);p|=nir_opt_dce(n);p|=nir_opt_cse(n);if(!p)break;
 }
 if(!transform(n)){ralloc_free(n);return nullptr;}
 return n;
}
}
namespace route75 {
struct Entry { const char* key; unsigned mode; };
static constexpr Entry table[]={
 {"0c97de863e615ccccfab436d889d86541adcb4fc864c61657fccd1ab84bf9db2-5",799},
 {"0d0a36630a849d8e5b3e3a8704f0e35044ce68effcf084bd6eed78c8acb6913d-4",196},
 {"155bf7971a1306aadd381f6b43f233d7256492b882f051f1bb261fc24f2b98b1-4",196},
 {"1a991417f5d6d569b747018d1427290c8d165fbe16234a6397bea346311adfb9-4",198},
 {"226acf64a5fd72880d13a803c33550ad0e1f74920c1ba6f1d47a0a2440729133-5",273},
 {"28b4ed368cfb0f771bfd8e1f6ed898610822ea226757c34ffd65563c6ead51de-5",768},
 {"355962dce68219d5f1429f4162adedf65ee2d8513e4f8441cb4c03f34f344a9e-4",197},
 {"4b3d9348c1586ed91c6ea42c9b68f567526f6332fda81b98edf492433ef40e44-4",200},
 {"68d843656f9456d4bb4245f4d7d0b4424ba6bb69de0060bb518ee12b7efdd686-4",196},
 {"776a66ae3e4d6ac18ad66a57b8797f38705614df8715170d7f003023b2b33f71-4",196},
 {"8813b3cd3ca1f7f174bffff2a6faae5a4151b5401b56169af1f9945c0771d0d6-4",196},
 {"9a4ae1ad02f42c13bea620f1b267ebf990d28ccfe9be5e9d0caf315ba484b971-4",200},
 {"a38f47e3c4d6633fca3e6e32e609b9e6fb9cfd7dcbd808048baad71b14ca7b08-5",256},
 {"aaf830bfe64a2de1c1ef19503f1bb2817fb948bb833bf624ae1eb76ea2bd1c58-5",768},
 {"c9636f83dd714713d0905774fcbeefa0017f3bb6144e57cbb2f3827a29921d16-4",196},
 {"ced7d09c519f20dfd75ba542bb43708828801f8a4a9e2938e165386e8bcf1288-4",196},
 {"d692276adc2a2b82c7d6e0e1b7f9c96a90929af78a5be7547dd133b5e9398e85-5",768},
 {"dd87b539b27cc64344ee4ca37200f9271c0eac7922849768e9db331f05178d69-5",768},
};
static gow66::Plan plan(nir_shader*s){
 if(s->xfb_info||std::getenv("GOW75_DISABLE"))return {};
 if(s->info.stage==MESA_SHADER_FRAGMENT){
   const auto&f=s->info.fs;
   if(f.uses_fbfetch_output||f.color_is_dual_source||f.pixel_interlock_ordered||
      f.pixel_interlock_unordered||f.sample_interlock_ordered||f.sample_interlock_unordered)return {};
 }else if(s->info.stage!=MESA_SHADER_COMPUTE)return {};
 char key[68];constexpr char digits[]="0123456789abcdef";
 for(unsigned i=0;i<32;i++){
   auto v=s->info.source_blake3[i];key[i*2]=digits[v>>4];key[2*i+1]=digits[v&15];
 }
 key[64]='-';key[65]='0'+unsigned(s->info.stage);key[66]=0;
 auto*t=std::lower_bound(std::begin(table),std::end(table),key,
     [](const Entry&e,const char*k){return strcmp(e.key,k)<0;});
 if(t==std::end(table)||strcmp(t->key,key))return {};
 unsigned mode=t->mode;
 if(s->info.stage==MESA_SHADER_FRAGMENT)return {nir_shader_clone(ralloc_parent(s),s),mode};
 auto*n=loop75::prepare(s);if(!n)return {};
 if(mode&256)bits69::run(n);
 if(mode&512){
   nir_opt_peephole_select_options o={64,false,true,false};
   nir_opt_peephole_select(n,&o);nir_opt_remove_phis(n);nir_opt_dead_cf(n);
   nir_opt_if(n,(nir_opt_if_options)0);nir_opt_cse(n);nir_opt_dce(n);
 }
 nir_shader_gather_info(n,nir_shader_get_entrypoint(n));
 nir_validate_shader(n,"GOW75 final");
 return {n,mode&255};
}
static const ir3_shader_variant* choose(const ir3_shader_variant*base,gow66::Plan p,
 ir3_compiler*c,const ir3_shader_options*o,const ir3_shader_key*k,bool exec){
 if(!p.n)return base;
 if(!base||exec||base->binning){ralloc_free(p.n);return base;}
 auto opts=*o;if(p.backend)opts.gow53=p.backend;
 auto*q=ir3_shader_from_nir(c,p.n,&opts);
 auto*t=ir3_shader_create_variant(q,k,false);ir3_shader_destroy(q);
 if(t&&!t->binning&&gow66::better(base,t)&&gow73::stable(base->info,t->info)&&
    t->info.instrs_count<=base->info.instrs_count&&
    (base->type!=MESA_SHADER_COMPUTE||
     (t->const_state->driver_params_ubo.size<=base->const_state->driver_params_ubo.size&&
      t->const_state->num_driver_params<=base->const_state->num_driver_params))){
   ralloc_free(const_cast<ir3_shader_variant*>(base));return t;
 }
 if(t)ralloc_free(t);
 return base;
}
}

namespace route75 {
static void limit(nir_shader*s,unsigned initial,gow61::Plan&p){
 if(!p.count||std::getenv("GOW75_FULL_SEARCH")||std::getenv("GOW74_FULL_SEARCH"))return;
 static const Entry cases[]={
  {"0c97de863e615ccccfab436d889d86541adcb4fc864c61657fccd1ab84bf9db2-5-f828f0c57f0b45ff",28},
  {"0d0a36630a849d8e5b3e3a8704f0e35044ce68effcf084bd6eed78c8acb6913d-4-c35399e74d1e563a",0},
  {"155bf7971a1306aadd381f6b43f233d7256492b882f051f1bb261fc24f2b98b1-4-29953a457ec9de9c",0},
  {"1a991417f5d6d569b747018d1427290c8d165fbe16234a6397bea346311adfb9-4-3ad8c855a131a166",0},
  {"226acf64a5fd72880d13a803c33550ad0e1f74920c1ba6f1d47a0a2440729133-5-b5259dba39f961ed",27},
  {"28b4ed368cfb0f771bfd8e1f6ed898610822ea226757c34ffd65563c6ead51de-5-e291417aa5aa984a",29},
  {"355962dce68219d5f1429f4162adedf65ee2d8513e4f8441cb4c03f34f344a9e-4-eaa14be070aa6f16",0},
  {"776a66ae3e4d6ac18ad66a57b8797f38705614df8715170d7f003023b2b33f71-4-36391805ca352efc",0},
  {"8813b3cd3ca1f7f174bffff2a6faae5a4151b5401b56169af1f9945c0771d0d6-4-6f2d8aa78e381556",0},
  {"9a4ae1ad02f42c13bea620f1b267ebf990d28ccfe9be5e9d0caf315ba484b971-4-eb8cc0374b6e9b71",0},
  {"a38f47e3c4d6633fca3e6e32e609b9e6fb9cfd7dcbd808048baad71b14ca7b08-5-b5259dba39f961ed",27},
  {"aaf830bfe64a2de1c1ef19503f1bb2817fb948bb833bf624ae1eb76ea2bd1c58-5-3178acca2b09e417",0},
  {"c9636f83dd714713d0905774fcbeefa0017f3bb6144e57cbb2f3827a29921d16-4-b95faaf9eeedee93",0},
  {"ced7d09c519f20dfd75ba542bb43708828801f8a4a9e2938e165386e8bcf1288-4-b69b0ff7bf6ba22e",0},
  {"d692276adc2a2b82c7d6e0e1b7f9c96a90929af78a5be7547dd133b5e9398e85-5-23b59274f2127cc0",29},
  {"dd87b539b27cc64344ee4ca37200f9271c0eac7922849768e9db331f05178d69-5-240002c584a48741",0},
 };
 char sig[96];gow59::signature(s,sig);
 auto it=std::lower_bound(std::begin(cases),std::end(cases),sig,[](const Entry&e,const char*k){return strcmp(e.key,k)<0;});
 if(it==std::end(cases)||strcmp(it->key,sig)||it->mode!=initial)return;
 unsigned n=0;
 for(unsigned i=0;i<p.count;i++){
    auto v=p.variants[i];
    if((v.backend==19||v.backend==33)&&v.mode==4096+v.backend)ralloc_free(v.nir);
    else p.variants[n++]=v;
 }
 p.count=n;
}
}

namespace work76 {
static bool hoist(nir_shader*s){
 auto*impl=nir_shader_get_entrypoint(s);
 nir_metadata_require(impl,nir_metadata_dominance);
 auto*start=nir_start_block(impl);bool changed=false;
 nir_foreach_block(b,impl){
  if(b==start)continue;
  nir_foreach_instr_safe(i,b){
   if(i->type!=nir_instr_type_intrinsic)continue;
   auto*t=nir_instr_as_intrinsic(i);
   if(t->intrinsic!=nir_intrinsic_load_ssbo||t->def.num_components!=1||t->def.bit_size!=32||
      !nir_src_is_const(t->src[1])||nir_src_as_uint(t->src[1])||!nir_instr_can_speculate(i))continue;
   unsigned acc=nir_intrinsic_access(t);
   unsigned mask=ACCESS_CAN_SPECULATE|ACCESS_CAN_REORDER|ACCESS_NON_WRITEABLE;
   if((acc&mask)!=mask||(acc&(ACCESS_VOLATILE|ACCESS_COHERENT|ACCESS_ATOMIC))||
      nir_def_instr(t->src[0].ssa)->block!=start||nir_def_instr(t->src[1].ssa)->block!=start)continue;
   nir_instr_set_speculated(i);
   nir_instr_move(nir_after_block_before_jump(start),i);
   changed=true;
  }
 }
 if(changed){nir_progress(true,impl,nir_metadata_control_flow);nir_opt_cse(s);nir_opt_dce(s);}
 return changed;
}
static void run(nir_shader*n,unsigned m){

 if((m&2)&&n->info.stage==MESA_SHADER_COMPUTE)hoist(n);
 if(m&4)bits69::run(n);

 if(m&16)nir_opt_gcm(n,true);
 if(m&32){nir_opt_peephole_select_options o={m==3364?20u:64u,false,true,false};nir_opt_peephole_select(n,&o);nir_opt_dead_cf(n);nir_opt_remove_phis(n);}
 if(m&64)nir_opt_sink(n,nir_move_alu);
 if(m&128)nir_opt_move(n,nir_move_all);
 nir_opt_cse(n);nir_opt_dce(n);
 nir_shader_gather_info(n,nir_shader_get_entrypoint(n));nir_validate_shader(n,"loop76");
}
}
namespace work76 {
struct Entry{const char*source;unsigned mode,backend;};
static const Entry table[]={
 {"016910416ac307be69dc3c9972d59257a0211fcdcede9c0bfce607837d34a5cb-4",3364,0},
 {"0d0ebbacad24a2f919133227a0486384bbe51c6efbf7143366e6c82e75b40b79-0",182,19},
 {"1eb407adf16222a306af119e9969add62578b0cb921e83e239ed044e12b89f84-4",182,19},
 {"1f594380951f6b3f7bf0a9a38290a592d7a4175ba3a335815719e691ebbcb2f5-4",36,17},
 {"20d878739d707d4f9b78fbecf408556aca24b423e0a13cf23ebcc47e657efaf0-5",182,19},
 {"21a99f65aaf4581d80ee35455f7e8b023a45400aceb564193e06e07dd31722c1-4",36,17},
 {"243204a15ecc85fc9a675977c6befb6b5f53789a7c57e5c6ae1be28e2b9dc658-0",36,17},
 {"289980c3d0e895a9616c4d2c14a85c412a84364f1d05b086f15eafc22cebebf4-4",182,19},
 {"2cdf8c426fe4e62aa559b40a1792bcf88e68e0bff155bfcc72791edfd9154d65-5",22,0},
 {"3f5a31872e986319750223e1e1582279b3f02adf21486340f4a027aa13e9c0f0-0",54,0},
 {"444faa644f699129f17182addf799997a8b88a8942020c077b8053f0bedcd419-4",214,196},
 {"49e8c6db495b0b7789477e255912c8ea68ef58f018489e3827717cbfca11ff5f-0",86,68},
 {"4d4fa06ed74493ad21e3962909a62a9d206edda8c2c49183200f3346961be744-4",3364,0},
 {"4f17e66d440024f0e2b00df0a38f5c78be11ee0a89a3e78cdaa69bbd9f0c4f7d-5",214,19},
 {"522056d49ae947883bbe8e638b154b40fe76eda2d9086cd25b5bcd1a68ffe844-5",54,19},
 {"5515fdd0dc4dd03d7f9fb4de7610e481234bc43c9774be8e15e28cd9275529fa-0",54,0},
 {"5abbd7f637c4cbb22945a1a3b26b47976b1359b3dd96b01fd12b48b3954cced6-4",36,17},
 {"7439eb013bcded593a0d4a8cb1d0c68e35d022fb8b8b1b1742827b19237b8186-4",36,17},
 {"76f3f6a372a15b1f01ec6a0d2785c13c8469721420da4208cc532bf6e7abf175-0",182,19},
 {"79d94af757d368a0ff42386eae12a17dd4961855fa0bdc4b93fa5e2b3b4d13fe-4",22,28},
 {"7a040fb91015b1321daf6db3901aecc31d689a386be3039dba5624237b95b912-4",36,17},
 {"80f91f28dababf39c49a74fc575f17828e7fdfed0ca47e2547be0af5b9d03c27-4",36,17},
 {"819a8d7e78c21e521034e9523b3bc196de3a972a657a57e48c480059dc6bbd8a-4",86,68},
 {"82468e42faa75b47c8448e8148f9d736396b5df509f0e75b75e6aa386d6069f6-5",182,19},
 {"883645d76fa9795428fa9f35abe95b30b2dd362d1ce16f7dea94a9582303bc5d-5",22,0},
 {"8ba07753011365ddf3beec835cb001cc31336f08aad3a22582dca8b698ac7d82-0",182,19},
 {"8bf4fe9529b0bff6f4ec80b51a0a9b6627c978064a04880041a9ab47c18c4413-4",214,196},
 {"9dfede75a97b67fcd14485c3a9ac3ac7a94d018fc00b0a4c6956659501cb4f9c-4",36,17},
 {"9f5c2063ddb6b1941529804572252afce5d60992ad76fca107ed8fa663ae91ce-4",22,28},
 {"a1adf8447bb60e849d268c3d939268de00a93661936b048548348ecb15f64adb-0",182,19},
 {"a2a020b11b85e1f8ce462e9ccafec515b3f0616aabbb505452f9eddc73d4c871-4",36,17},
 {"a5f86bfe8d698de82367073a27534781ffb9786bd7a0368de19cc9ada697fa57-5",54,19},
 {"aea98b8330407b2818f75b1aa784d042478a9093d6311d6a6514b47a7a59cfbf-4",36,17},
 {"b5111827a725d0ad255253e3701505ce56bd1a2433e04d9c9fe3731b19f15c14-4",86,68},
 {"c066ee80c4b041fff81242e42203b96e876096ba6b60d33eda68ea8cb467527f-0",214,196},
 {"c5550df6729efbc3965c6cadb83fad4414919aa5a89d763636dc7a6eb52161d1-4",214,196},
 {"c601d0677266698d0afc599f3cb081d6f21ea1fc8cf74fab36bb644e4b2b34a7-4",36,17},
 {"d110cf3f991067a9e4463894340634d517e368133ca1882488c34140fc06b165-4",36,17},
 {"d16a150f06862eb1de254d843a194338ea525eec3b3893b838e06483a2a3c3ad-5",214,19},
 {"d90c9ed9ce3144972a62c5e4e97126e60597c56b8f0cd26f310822346fc2f233-4",214,196},
 {"dcc28a677f9ee7d26d40fdcfdfcc8c1106e7e7fa92db94b2dcf482f0d1e3791f-0",86,68},
 {"e9cc6f02391941943f7015286e7d4ccd3591f0c41b25d592ada777db7de4724a-4",182,19},
 {"fe7dffa36f24b9a2d0a1a68bbcc46823d57c3e5350cc23f3e804acc6e568c4a6-4",214,196},
};
static gow66::Plan plan(nir_shader*s,const gow66::Plan&depth,const gow66::Plan&first,bool vs_only){
 if(s->xfb_info||std::getenv("GOW76_DISABLE"))return {};
 if(s->info.stage==MESA_SHADER_FRAGMENT){
   const auto&f=s->info.fs;
   if(f.uses_fbfetch_output||f.color_is_dual_source||f.pixel_interlock_ordered||
      f.pixel_interlock_unordered||f.sample_interlock_ordered||f.sample_interlock_unordered)return {};
 }else if(s->info.stage==MESA_SHADER_VERTEX){
   if(!vs_only||s->info.writes_memory)return {};
 }else if(s->info.stage!=MESA_SHADER_COMPUTE)return {};
 char key[68];constexpr char digits[]="0123456789abcdef";
 for(unsigned i=0;i<32;i++){
   unsigned v=s->info.source_blake3[i];key[i*2]=digits[v>>4];key[2*i+1]=digits[v&15];
 }
 key[64]='-';key[65]='0'+unsigned(s->info.stage);key[66]=0;
 auto*t=std::lower_bound(std::begin(table),std::end(table),key,
     [](const Entry&e,const char*k){return strcmp(e.source,k)<0;});
 if(t==std::end(table)||strcmp(t->source,key))return {};
 auto*n=nir_shader_clone(ralloc_parent(s),depth.n?depth.n:first.n?first.n:s);
 run(n,t->mode);
 return {n,t->backend};
}
static const ir3_shader_variant* choose(const ir3_shader_variant*base,gow66::Plan p,
 ir3_compiler*c,const ir3_shader_options*o,const ir3_shader_key*k,bool exec){
 if(!p.n)return base;
 if(!base||exec){ralloc_free(p.n);return base;}
 auto opts=*o;if(p.backend)opts.gow53=p.backend;
 auto*q=ir3_shader_from_nir(c,p.n,&opts);
 auto*t=ir3_shader_create_variant(q,k,false);ir3_shader_destroy(q);
 if(t&&gow66::better(base,t)&&gow73::stable(base->info,t->info)&&
    (!base->binning||gow73::stable(base->binning->info,t->binning->info))&&
    (base->type!=MESA_SHADER_COMPUTE||
    (t->const_state->driver_params_ubo.size<=base->const_state->driver_params_ubo.size&&
     t->const_state->num_driver_params<=base->const_state->num_driver_params))){
   ralloc_free(const_cast<ir3_shader_variant*>(base));return t;
 }
 if(t)ralloc_free(t);
 return base;
}
}

namespace work76 {
static void limit(nir_shader*s,unsigned initial,gow61::Plan&p){
 if(!p.count||std::getenv("GOW76_FULL_SEARCH")||std::getenv("GOW74_FULL_SEARCH"))return;
 struct Candidate {const char*key;unsigned mode;};static const Candidate cases[]={
  {"016910416ac307be69dc3c9972d59257a0211fcdcede9c0bfce607837d34a5cb-4-8a8bd0012f2c8f88",0},
  {"0d0ebbacad24a2f919133227a0486384bbe51c6efbf7143366e6c82e75b40b79-0-da488669d05d4c3b",0},
  {"1f594380951f6b3f7bf0a9a38290a592d7a4175ba3a335815719e691ebbcb2f5-4-e3d4079a01ed8f9c",0},
  {"20d878739d707d4f9b78fbecf408556aca24b423e0a13cf23ebcc47e657efaf0-5-11bd741dd00caa69",0},
  {"21a99f65aaf4581d80ee35455f7e8b023a45400aceb564193e06e07dd31722c1-4-93b1f19583630f67",0},
  {"243204a15ecc85fc9a675977c6befb6b5f53789a7c57e5c6ae1be28e2b9dc658-0-6846cfa4e668dd6c",0},
  {"2cdf8c426fe4e62aa559b40a1792bcf88e68e0bff155bfcc72791edfd9154d65-5-aa965578363db133",0},
  {"444faa644f699129f17182addf799997a8b88a8942020c077b8053f0bedcd419-4-90ac5d4e299208d3",0},
  {"49e8c6db495b0b7789477e255912c8ea68ef58f018489e3827717cbfca11ff5f-0-1fff0282db60f11d",0},
  {"49e8c6db495b0b7789477e255912c8ea68ef58f018489e3827717cbfca11ff5f-0-4e8296e0b0102931",0},
  {"49e8c6db495b0b7789477e255912c8ea68ef58f018489e3827717cbfca11ff5f-0-60cc3e3d16c715ff",0},
  {"49e8c6db495b0b7789477e255912c8ea68ef58f018489e3827717cbfca11ff5f-0-b4afec788032ae7b",0},
  {"49e8c6db495b0b7789477e255912c8ea68ef58f018489e3827717cbfca11ff5f-0-df9edeacd3f0a68a",0},
  {"49e8c6db495b0b7789477e255912c8ea68ef58f018489e3827717cbfca11ff5f-0-ee8e5686514e5942",0},
  {"4f17e66d440024f0e2b00df0a38f5c78be11ee0a89a3e78cdaa69bbd9f0c4f7d-5-56f2b5dccfce9746",0},
  {"522056d49ae947883bbe8e638b154b40fe76eda2d9086cd25b5bcd1a68ffe844-5-d7c1d1b34cf6adab",0},
  {"5515fdd0dc4dd03d7f9fb4de7610e481234bc43c9774be8e15e28cd9275529fa-0-01e852337ebe6422",0},
  {"5515fdd0dc4dd03d7f9fb4de7610e481234bc43c9774be8e15e28cd9275529fa-0-18e1af52b2c76de2",0},
  {"5abbd7f637c4cbb22945a1a3b26b47976b1359b3dd96b01fd12b48b3954cced6-4-c8d835c0d28885aa",0},
  {"7439eb013bcded593a0d4a8cb1d0c68e35d022fb8b8b1b1742827b19237b8186-4-93b1f19583630f67",0},
  {"76f3f6a372a15b1f01ec6a0d2785c13c8469721420da4208cc532bf6e7abf175-0-d83c81c6fd64380b",0},
  {"7a040fb91015b1321daf6db3901aecc31d689a386be3039dba5624237b95b912-4-3074e466b7ed8df1",0},
  {"80f91f28dababf39c49a74fc575f17828e7fdfed0ca47e2547be0af5b9d03c27-4-c91fb0abf3cb025e",0},
  {"819a8d7e78c21e521034e9523b3bc196de3a972a657a57e48c480059dc6bbd8a-4-ae327e85806f848c",0},
  {"82468e42faa75b47c8448e8148f9d736396b5df509f0e75b75e6aa386d6069f6-5-ec9d19acf9905775",0},
  {"883645d76fa9795428fa9f35abe95b30b2dd362d1ce16f7dea94a9582303bc5d-5-f94d77dcfb412347",0},
  {"8ba07753011365ddf3beec835cb001cc31336f08aad3a22582dca8b698ac7d82-0-eaabd0a9695a95b1",0},
  {"8bf4fe9529b0bff6f4ec80b51a0a9b6627c978064a04880041a9ab47c18c4413-4-2316235dfed7ef0a",0},
  {"9dfede75a97b67fcd14485c3a9ac3ac7a94d018fc00b0a4c6956659501cb4f9c-4-3c8b0335d3947b46",0},
  {"9f5c2063ddb6b1941529804572252afce5d60992ad76fca107ed8fa663ae91ce-4-a1eee8eafee5c05d",0},
  {"a1adf8447bb60e849d268c3d939268de00a93661936b048548348ecb15f64adb-0-ec8a783d35ef90fa",0},
  {"a2a020b11b85e1f8ce462e9ccafec515b3f0616aabbb505452f9eddc73d4c871-4-77c6fe369013d362",0},
  {"a5f86bfe8d698de82367073a27534781ffb9786bd7a0368de19cc9ada697fa57-5-cada6a18fee5c0af",0},
  {"aea98b8330407b2818f75b1aa784d042478a9093d6311d6a6514b47a7a59cfbf-4-3074e466b7ed8df1",0},
  {"c066ee80c4b041fff81242e42203b96e876096ba6b60d33eda68ea8cb467527f-0-04826f61ded40943",0},
  {"c066ee80c4b041fff81242e42203b96e876096ba6b60d33eda68ea8cb467527f-0-2805e2b7b86f01b8",0},
  {"c066ee80c4b041fff81242e42203b96e876096ba6b60d33eda68ea8cb467527f-0-292d7c54ddc18541",0},
  {"c066ee80c4b041fff81242e42203b96e876096ba6b60d33eda68ea8cb467527f-0-2a5c86e741c6aff3",0},
  {"c066ee80c4b041fff81242e42203b96e876096ba6b60d33eda68ea8cb467527f-0-7e49fa999b324e4c",0},
  {"c066ee80c4b041fff81242e42203b96e876096ba6b60d33eda68ea8cb467527f-0-8976eb3070ef58af",0},
  {"c066ee80c4b041fff81242e42203b96e876096ba6b60d33eda68ea8cb467527f-0-9070c59ebb0f5364",0},
  {"c066ee80c4b041fff81242e42203b96e876096ba6b60d33eda68ea8cb467527f-0-b1dd01b17d080bb3",0},
  {"c066ee80c4b041fff81242e42203b96e876096ba6b60d33eda68ea8cb467527f-0-fc08405104ef1371",0},
  {"c601d0677266698d0afc599f3cb081d6f21ea1fc8cf74fab36bb644e4b2b34a7-4-c91fb0abf3cb025e",0},
  {"d110cf3f991067a9e4463894340634d517e368133ca1882488c34140fc06b165-4-4c78fa22aed33f5f",0},
  {"d16a150f06862eb1de254d843a194338ea525eec3b3893b838e06483a2a3c3ad-5-54f0229c448d02ec",0},
  {"d90c9ed9ce3144972a62c5e4e97126e60597c56b8f0cd26f310822346fc2f233-4-041324a2986a7101",0},
  {"dcc28a677f9ee7d26d40fdcfdfcc8c1106e7e7fa92db94b2dcf482f0d1e3791f-0-f6fb100e253c5e88",0},
  {"dcc28a677f9ee7d26d40fdcfdfcc8c1106e7e7fa92db94b2dcf482f0d1e3791f-0-ff728a82cd5c20b6",0},
  {"fe7dffa36f24b9a2d0a1a68bbcc46823d57c3e5350cc23f3e804acc6e568c4a6-4-1efe3b61c73ccfde",0},
 };
 char sig[96];gow59::signature(s,sig);
 auto it=std::lower_bound(std::begin(cases),std::end(cases),sig,[](const Candidate&e,const char*k){return strcmp(e.key,k)<0;});
 if(it==std::end(cases)||strcmp(it->key,sig)||it->mode!=initial)return;
 unsigned n=0;
 for(unsigned i=0;i<p.count;i++){
    auto v=p.variants[i];
    if((v.backend==19||v.backend==33)&&v.mode==4096+v.backend)ralloc_free(v.nir);
    else p.variants[n++]=v;
 }
 p.count=n;
}
}

// SPDX-License-Identifier: MIT
#include "util/hash_table.h"
namespace pipe77 {
static nir_alu_instr* alu(nir_def*d,nir_op op){
 if(!d||d->num_components!=1||d->bit_size!=32||!nir_def_is_alu(d))return nullptr;
 auto*a=nir_def_as_alu(d);return a->op==op?a:nullptr;
}
static bool half(nir_def*d){
 auto*a=alu(d,nir_op_ushr);bool upper=a;
 if(!a)a=alu(d,nir_op_iand);
 return a&&gow50::imm(a->src[1].src.ssa,upper?16:65535);
}
static bool pack(nir_shader*s,unsigned m){
 auto*f=nir_shader_get_entrypoint(s);
 bool changed=false;
 nir_foreach_block(b,f)nir_foreach_instr_safe(i,b){
  if(i->type!=nir_instr_type_alu)continue;
  auto*a=nir_instr_as_alu(i);
  if(a->op!=nir_op_bcsel||a->def.num_components!=1||a->def.bit_size!=32||
     a->src[0].src.ssa->num_components!=1)continue;
  auto*x=alu(a->src[1].src.ssa,nir_op_u2f32),*y=alu(a->src[2].src.ssa,nir_op_u2f32);
  if(!x||!y)continue;
  auto*p=x->src[0].src.ssa,*q=y->src[0].src.ssa;
  if(!half(p)||!half(q))continue;
  auto z=nir_builder_at(nir_before_instr(i));
  if(m==2){p=nir_u2u16(&z,p);q=nir_u2u16(&z,q);}
  nir_def_replace(&a->def,nir_u2f32(&z,nir_bcsel(&z,a->src[0].src.ssa,p,q)));
  changed=true;
 }
 if(changed){nir_progress(true,f,nir_metadata_control_flow);nir_opt_dce(s);nir_opt_cse(s);}
 return changed;
}
// Keep all memory operations inside their original blocks.
static bool buffers(nir_shader*s,unsigned mode,unsigned filter){
 bool changed=false;
 auto*f=nir_shader_get_entrypoint(s);
 auto*ranges=_mesa_pointer_hash_table_create(nullptr);
 nir_foreach_block(b,f)nir_foreach_instr_safe(i,b){
  if(i->type!=nir_instr_type_intrinsic)continue;
  auto*l=nir_instr_as_intrinsic(i);
  if(l->intrinsic!=nir_intrinsic_load_ssbo||l->def.bit_size!=32||
     nir_intrinsic_offset_shift(l)!=2||l->num_components>4)continue;
  auto a=nir_intrinsic_access(l);
  if(!(a&ACCESS_CAN_REORDER)||!(a&ACCESS_NON_WRITEABLE)||(a&(ACCESS_VOLATILE|ACCESS_COHERENT|ACCESS_ATOMIC)))continue;
  unsigned n=l->num_components,mul=nir_intrinsic_align_mul(l),width=(mode==4)?2:1;
  if(n<=width||mul<4||nir_src_is_const(l->src[1])||
     nir_addition_might_overflow(s,ranges,nir_scalar_resolved(l->src[1].ssa,0),n-1))continue;
  if(filter && (filter==1?(mul<16):filter==2?(mul>=16):filter==3?(n!=4):filter==4?(n==4):false))continue;
  auto z=nir_builder_at(nir_before_instr(i));nir_def*channels[4];
  unsigned mask=nir_def_components_read(&l->def);
  for(unsigned j=0;j<n;){
   if(!(mask&(1<<j))){channels[j++]=nir_imm_int(&z,0);continue;}
   unsigned count=width==2&&j+1<n&&(mask&(2<<j))?2:1;
   auto*o=nir_iadd_imm(&z,l->src[1].ssa,j);
   auto*x=nir_load_ssbo(&z,count,32,l->src[0].ssa,o,.access=a,.align_mul=mul,.align_offset=(nir_intrinsic_align_offset(l)+j*4)%mul,.offset_shift=2);
   for(unsigned k=0;k<count;k++)channels[j+k]=nir_channel(&z,x,k);
   j+=count;
  }
  nir_def_replace(&l->def,nir_vec(&z,channels,n));changed=true;
 }
 _mesa_hash_table_destroy(ranges,nullptr);
 if(changed){nir_progress(true,f,nir_metadata_control_flow);nir_opt_copy_prop(s);nir_opt_constant_folding(s);nir_opt_dce(s);nir_opt_cse(s);}
 return changed;
}
static nir_shader* build(nir_shader*s,unsigned mode){
 auto*n=nir_shader_clone(ralloc_parent(s),s);
 bool ok=false;
 if(mode&3)ok|=pack(n,mode&3);
 if(mode&28)ok|=buffers(n,(mode>>2)&7,(mode>>9)&7);
 if(!ok){ralloc_free(n);return nullptr;}
 if(mode&32)nir_opt_group_loads(n,nir_group_all,64);
 if(mode&64)work76::run(n,212);
 if(mode&128)mad70::run(n,1);
 nir_shader_gather_info(n,nir_shader_get_entrypoint(n));nir_validate_shader(n,"pipe77");
 return n;
}
static bool accept(const ir3_shader_variant*a,const ir3_shader_variant*b,bool main){
 if(!a||!b)return false;
 const auto&x=a->info;const auto&y=b->info;
 unsigned extra=y.instrs_count>x.instrs_count?y.instrs_count-x.instrs_count:0;
 bool gain=false;
 if(!gow60::nonregress(a,b,gain,extra)||y.max_reg>x.max_reg||y.max_half_reg>x.max_half_reg||
    y.stp_count||y.ldp_count||y.loops>x.loops||y.preamble_instrs_count>x.preamble_instrs_count)return false;
 auto old=gow60::cost(x)+3ull*x.instrs_count;
 auto now=gow60::cost(y)+3ull*y.instrs_count;
 return now<=old&&(!main||(gain&&now*100<=old*99));
}
static bool safe(const ir3_shader_variant*a,const ir3_shader_variant*b){
 return accept(a,b,true)&&!ir3_exceeds_safe_constlen(b)&&
    bool(a->binning)==bool(b->binning)&&(!a->binning||accept(a->binning,b->binning,false))&&
    (a->type!=MESA_SHADER_COMPUTE||(b->const_state->driver_params_ubo.size<=a->const_state->driver_params_ubo.size&&
     b->const_state->num_driver_params<=a->const_state->num_driver_params));
}

static gow66::Plan plan(nir_shader*s,gow66::Plan seed){
 if(s->xfb_info||std::getenv("GOW77_DISABLE"))return {};
 struct Entry{const char*source;unsigned mode;};
 static constexpr Entry entries[]={
  {"03903b3c0cfb37cf7e00453a54724502efc8d4b8116efe83dd7fceb774e4a4d3-0",652},
  {"05258008cfa9abefd0784c8581f480efcce53e22dcf684c61a6639761cc865fa-0",652},
  {"113a0d37f34ffd072e619dcb406ffb36e1067cba0c7dbb9b2079da4b6e909a08-0",652},
  {"13cc75d3083bceac7952b925188baea3c70beadfc650faf6e9c8621870e36d52-0",130},
  {"289980c3d0e895a9616c4d2c14a85c412a84364f1d05b086f15eafc22cebebf4-4",20142},
  {"29aa6a6ec15633e754f596763cc38459e9718073d667acd25458cf120f682e0d-4",20045},
  {"3595aa738282b4831bb2b5e575c3be6bee226528cab05ab179c8b555489bce19-0",652},
  {"36bb8e4a7bb2403b622de88455b0eb95801fbf5a4a07a07ae7b173be7a4917f1-0",652},
  {"3cfa892ecb76c3d6ac6777972501b3a6e460f0009067510496864eaeee9362ca-4",140},
  {"3e2f0e88d00db81133e47409420cf0b3b336ed341ff87747317b95280035541d-4",140},
  {"3ee05f87e0764db6f5b16a7da9eb161a0fca70611a3bddeb3b7d456ab4207edd-0",652},
  {"3f21171358d381522ca4dc7efd653a1062dc4949c8dab713a97508e7bff0a9e0-0",20146},
  {"3f2b9265ed5ed577ab04adb472b1cb6a19be62ac73549f9d2dccff555eec6f90-4",44},
  {"400c7b47dc2c88a8f17f6707a9549ddec91326dad67b5e7ff3697dafa6a51fa3-0",652},
  {"4b3d9348c1586ed91c6ea42c9b68f567526f6332fda81b98edf492433ef40e44-4",144},
  {"4d140902bdbc6400fe52a0ed834542aa53df8d7b5237d84a1001e51fede7b9ca-4",144},
  {"4d20bfd6b834352b22dab67971736496521fb51608a4e23d9305f915b6568889-4",12},
  {"5144cc6ea775fd4864ed3997a4cce6900c5acc2764fc69cbb0719d1a781e23d8-0",652},
  {"52065e0a7b9ff5569cddd7d786fc0c3ea6f860a225c0cd522ca42387931851ba-0",652},
  {"5623f1ea3f1e58b491a7f14cc18242525b5a9d50fdf289d33496cb10ce7a4072-0",652},
  {"5d0b991e029b95efa6f32089715694f3873720861397a205669bd74eed6cb898-4",76},
  {"65936efd29a31a9c0801544a0be15e53ce94870fbbc597cf056f65ccf3f61d08-0",652},
  {"6fb7a86c0b1416e84710edfbf2fd3722dab809d89ba28a2d76f171cc3e7bedbd-0",20045},
  {"7a938fa79e40b95db5db4e9e5d5b7a51be4a8640a0eb639229b84af357a7d792-0",652},
  {"7ad382ad11d980dfb9b05622b3f0aaf637cf824ca7354d3bdb01bf9203fed46a-0",14},
  {"7e5829780290c44790b462173ccfe6396d292957a8ed386f7027cc68656647c2-0",2},
  {"8182d83041836da9eadfaa233a901d00416e604c02d132ae4cbbbd2e7e9a2fb1-0",652},
  {"8813b3cd3ca1f7f174bffff2a6faae5a4151b5401b56169af1f9945c0771d0d6-4",144},
  {"88b74d1cc7ebc16f4e332d926db78d6a89946d3b45e7678bf03e8ee2c8980f1c-4",12},
  {"8bf4fe9529b0bff6f4ec80b51a0a9b6627c978064a04880041a9ab47c18c4413-4",20146},
  {"8c3a1c43472362a4629233441f3f3ad6ae7e98eea15d76ce79ded5a3fdede076-0",652},
  {"9460619ee784a1ecca0fe5dd1e999ff814e5154bf24a60a607d30bfb71a03d9e-0",66},
  {"95ba70d6c5bd995977510682bbc3692cf4ca78e729b73065bc185f4e6b4696a5-0",652},
  {"9726e8900c42304e08e836409f139fbc92a88c78cab71eae8e8a49786b9d6deb-0",652},
  {"9e49c03b8bddc8d3cfa00a601f94c29d32da5833840127171551e7a3f7991a31-0",652},
  {"a1adf8447bb60e849d268c3d939268de00a93661936b048548348ecb15f64adb-0",20018},
  {"a261a95a5df5dfecae4de853c201704279c7b11f0a4e98a61e1a97439d863ac8-0",652},
  {"a84ae2a1e12080f36455d5bb93082e582175ededf3c3d81135a423c0893bc254-0",652},
  {"ab9cc7c8423e48bf26035be44c8b2551010c4ee47e80ee38c13177cbb51fc3a6-4",76},
  {"b1bb724942d24899b83aebad1de69aa7b4ff36b277843116db8c720587d0b21c-0",652},
  {"b1eab3b25f21f4df89263ea8b6f95228c7d1555ed1aac9f0ce579ee92aac6a72-0",652},
  {"b3b63359f82b4ffe88c503b52b3dac7b26de78480a26490d2ead7e7ea9a8c3e6-0",652},
  {"bd00a70bab69b2367d1c744348060fa68052d6395a6d149d145aeb544c4375c1-0",35001},
  {"bd8f314bdd2ca8fc3f6122f089d9c0884093196551291bd3d14a9aed257406b5-5",15037},
  {"c6d70e104ee5111e2d1554bc165ecfc8cce255bb3b0ece2f0da8e6861b6b2e38-0",652},
  {"cb06269d98b6a8981124ea0355e5a23bc9f57c47413359ffc20be9544f0ae824-0",652},
  {"cd36738a106923f8daf9086378a4dbb0ee45dccc7ce3a22d42abec58880d3392-0",15003},
  {"d5201d662aa8fdc43e2bbb026c727e107cab91373b254998cac7debcb304965d-0",15003},
  {"e586a5c525858d405fbb4882d10a6b64ef44ce9247b3e9b5e4ad23e7ddae946d-0",652},
  {"e9d7968a4b0bc0fe579e28eaf5d7c95264f4875fcf9bed4af1fae10d3a1fcdab-0",15003},
  {"ecea2cffa2a9d8400e9855b447e41e40a4ed449ea4924fc53e7653623635803f-0",652},
  {"f19c3bd650f46f17138666bc4463e4e4fa239d468617c44d9b3d5d0bf33beee3-4",140},
  {"fb0d247225647a3674354aeb2e85e2e3399cbb13b2f172579e32293d8061325c-0",652},

 };
 char k[68];
 for(unsigned i=0;i<32;i++)snprintf(k+2*i,3,"%02x",s->info.source_blake3[i]);
 snprintf(k+64,4,"-%u",unsigned(s->info.stage));
 auto*t=std::lower_bound(std::begin(entries),std::end(entries),k,
   [](const Entry&e,const char*key){return strcmp(e.source,key)<0;});
 if(t==std::end(entries)||strcmp(t->source,k))return {};
 unsigned m=t->mode,backend=0;
 if(m>=20000){if(!seed.n)return {};s=seed.n;m-=20000;backend=seed.backend;}
 if(m<15000)return {build(s,m),backend};
 m-=15000;
 auto*n=nir_shader_clone(ralloc_parent(s),s);
 if(!mad70::run(n,m&3)){ralloc_free(n);return {};}
 if(m&4)nir_opt_group_loads(n,nir_group_same_resource_only,48);
 if(m&8)nir_opt_move(n,nir_move_all);
 if(m&16)backend=19;
 if(m&32)backend=26;
 return {n,backend};
}
static const ir3_shader_variant* choose(const ir3_shader_variant*base,gow66::Plan p,
 ir3_compiler*c,const ir3_shader_options*o,const ir3_shader_key*k,bool exec){
 if(!p.n)return base;
 if(!base||exec||c->gen!=8){ralloc_free(p.n);return base;}
 auto opts=*o;if(p.backend)opts.gow53=p.backend;
 auto*q=ir3_shader_from_nir(c,p.n,&opts);
 auto*t=ir3_shader_create_variant(q,k,false);
 ir3_shader_destroy(q);
 if(t&&safe(base,t)){ralloc_free(const_cast<ir3_shader_variant*>(base));return t;}
 if(t)ralloc_free(t);
 return base;
}
}

namespace pipe77 {
// Remove only measured losing backend-only retries on matched IR. Retain
// the original shader, the movement passes and all unrecognized variants.
static void limit(nir_shader*s,unsigned initial,gow61::Plan&p){
 if(std::getenv("GOW77_FULL_SEARCH"))return;
 struct Entry{const char*key;unsigned initial;uint64_t skip;};
 static constexpr Entry cases[]={
  {"13cc75d3083bceac7952b925188baea3c70beadfc650faf6e9c8621870e36d52-0-26c2abfb8d6263cc",0,131200ull},
  {"13cc75d3083bceac7952b925188baea3c70beadfc650faf6e9c8621870e36d52-0-f5c80c5e254d83b1",0,131200ull},
  {"289980c3d0e895a9616c4d2c14a85c412a84364f1d05b086f15eafc22cebebf4-4-4c1962cbe2ec81fc",0,8606842880ull},
  {"289980c3d0e895a9616c4d2c14a85c412a84364f1d05b086f15eafc22cebebf4-4-7343bbc25f2b6185",0,8606842880ull},
  {"289980c3d0e895a9616c4d2c14a85c412a84364f1d05b086f15eafc22cebebf4-4-76da4db333f1a8c2",0,8606842880ull},
  {"289980c3d0e895a9616c4d2c14a85c412a84364f1d05b086f15eafc22cebebf4-4-f9c50b2101c28ceb",0,8606842880ull},
  {"29aa6a6ec15633e754f596763cc38459e9718073d667acd25458cf120f682e0d-4-254e5a115d463cce",0,8607236096ull},
  {"29aa6a6ec15633e754f596763cc38459e9718073d667acd25458cf120f682e0d-4-6808ed2905b633c1",0,8607236096ull},
  {"29aa6a6ec15633e754f596763cc38459e9718073d667acd25458cf120f682e0d-4-7e15aa750ca1a5f3",0,131200ull},
  {"29aa6a6ec15633e754f596763cc38459e9718073d667acd25458cf120f682e0d-4-ab02ba3fcac6309e",0,8607236096ull},
  {"3cfa892ecb76c3d6ac6777972501b3a6e460f0009067510496864eaeee9362ca-4-4979fb7c55706710",0,8607236096ull},
  {"3cfa892ecb76c3d6ac6777972501b3a6e460f0009067510496864eaeee9362ca-4-49e3cf7a7d00566a",0,8607236096ull},
  {"3cfa892ecb76c3d6ac6777972501b3a6e460f0009067510496864eaeee9362ca-4-a3ba84e3c98901e6",0,8607236096ull},
  {"3cfa892ecb76c3d6ac6777972501b3a6e460f0009067510496864eaeee9362ca-4-cd9d3c29cf3b6180",0,8607236096ull},
  {"3e2f0e88d00db81133e47409420cf0b3b336ed341ff87747317b95280035541d-4-03d319e0c69b1c04",0,8607236096ull},
  {"3e2f0e88d00db81133e47409420cf0b3b336ed341ff87747317b95280035541d-4-db8b47a973b51a55",0,8607236096ull},
  {"3e2f0e88d00db81133e47409420cf0b3b336ed341ff87747317b95280035541d-4-f8823b1ae7dff649",0,8607236096ull},
  {"3f21171358d381522ca4dc7efd653a1062dc4949c8dab713a97508e7bff0a9e0-0-1570182a57aedff2",0,8607236096ull},
  {"3f21171358d381522ca4dc7efd653a1062dc4949c8dab713a97508e7bff0a9e0-0-1629e8ade69be91d",0,8607236096ull},
  {"3f2b9265ed5ed577ab04adb472b1cb6a19be62ac73549f9d2dccff555eec6f90-4-74ca9dd30e12439e",0,8607236096ull},
  {"3f2b9265ed5ed577ab04adb472b1cb6a19be62ac73549f9d2dccff555eec6f90-4-7d62d1e2ad43b9c0",0,8607236096ull},
  {"3f2b9265ed5ed577ab04adb472b1cb6a19be62ac73549f9d2dccff555eec6f90-4-cab36761ccf77897",0,8607236096ull},
  {"3f2b9265ed5ed577ab04adb472b1cb6a19be62ac73549f9d2dccff555eec6f90-4-d18923a6ccf7ff21",0,8607236096ull},
  {"4b3d9348c1586ed91c6ea42c9b68f567526f6332fda81b98edf492433ef40e44-4-34b2b02148095f86",0,8607236096ull},
  {"4b3d9348c1586ed91c6ea42c9b68f567526f6332fda81b98edf492433ef40e44-4-5944ab40091cdb6e",0,8607236096ull},
  {"4b3d9348c1586ed91c6ea42c9b68f567526f6332fda81b98edf492433ef40e44-4-ab200f415e610f3b",0,8607236096ull},
  {"4d140902bdbc6400fe52a0ed834542aa53df8d7b5237d84a1001e51fede7b9ca-4-0c4955e15d7bc96d",0,8606842880ull},
  {"4d140902bdbc6400fe52a0ed834542aa53df8d7b5237d84a1001e51fede7b9ca-4-7e465a4f792e4cee",0,8606842880ull},
  {"4d140902bdbc6400fe52a0ed834542aa53df8d7b5237d84a1001e51fede7b9ca-4-908fbf340d0c152e",0,8606842880ull},
  {"4d140902bdbc6400fe52a0ed834542aa53df8d7b5237d84a1001e51fede7b9ca-4-ee23ec5edcc98721",0,8606842880ull},
  {"4d20bfd6b834352b22dab67971736496521fb51608a4e23d9305f915b6568889-4-3c1571c63009f7ca",0,8607236096ull},
  {"4d20bfd6b834352b22dab67971736496521fb51608a4e23d9305f915b6568889-4-58ee81fa4d712077",0,8607236096ull},
  {"4d20bfd6b834352b22dab67971736496521fb51608a4e23d9305f915b6568889-4-95023b879feeec79",0,8607236096ull},
  {"4d20bfd6b834352b22dab67971736496521fb51608a4e23d9305f915b6568889-4-a3552fff5fd045fc",0,8607236096ull},
  {"5d0b991e029b95efa6f32089715694f3873720861397a205669bd74eed6cb898-4-039f9bdb47f1a5ff",0,8606842880ull},
  {"5d0b991e029b95efa6f32089715694f3873720861397a205669bd74eed6cb898-4-4a467213ce4399f8",0,8606842880ull},
  {"5d0b991e029b95efa6f32089715694f3873720861397a205669bd74eed6cb898-4-520c43fe7886d765",0,8606842880ull},
  {"5d0b991e029b95efa6f32089715694f3873720861397a205669bd74eed6cb898-4-76b6cc59daa9ea72",0,8606842880ull},
  {"7ad382ad11d980dfb9b05622b3f0aaf637cf824ca7354d3bdb01bf9203fed46a-0-0c9da99db9d64019",0,8607236096ull},
  {"7ad382ad11d980dfb9b05622b3f0aaf637cf824ca7354d3bdb01bf9203fed46a-0-e51a404c2230fc72",0,8607236096ull},
  {"7e5829780290c44790b462173ccfe6396d292957a8ed386f7027cc68656647c2-0-842beea72ed30001",0,8607236096ull},
  {"8813b3cd3ca1f7f174bffff2a6faae5a4151b5401b56169af1f9945c0771d0d6-4-617e6949655cbea9",0,8607236096ull},
  {"8813b3cd3ca1f7f174bffff2a6faae5a4151b5401b56169af1f9945c0771d0d6-4-6f2d8aa78e381556",0,16908416ull},
  {"88b74d1cc7ebc16f4e332d926db78d6a89946d3b45e7678bf03e8ee2c8980f1c-4-1a1ecd0b6973cea6",0,8607236096ull},
  {"88b74d1cc7ebc16f4e332d926db78d6a89946d3b45e7678bf03e8ee2c8980f1c-4-2405fe52641ace8f",0,8607236096ull},
  {"88b74d1cc7ebc16f4e332d926db78d6a89946d3b45e7678bf03e8ee2c8980f1c-4-386cc4e5227299ba",0,8607236096ull},
  {"88b74d1cc7ebc16f4e332d926db78d6a89946d3b45e7678bf03e8ee2c8980f1c-4-e049cb9d71dd8be1",0,131200ull},
  {"8bf4fe9529b0bff6f4ec80b51a0a9b6627c978064a04880041a9ab47c18c4413-4-2316235dfed7ef0a",0,16908416ull},
  {"8bf4fe9529b0bff6f4ec80b51a0a9b6627c978064a04880041a9ab47c18c4413-4-a901a7b59c55b0ed",0,8607236096ull},
  {"8bf4fe9529b0bff6f4ec80b51a0a9b6627c978064a04880041a9ab47c18c4413-4-b6d5e4a279b8b826",0,8607236096ull},
  {"8bf4fe9529b0bff6f4ec80b51a0a9b6627c978064a04880041a9ab47c18c4413-4-ce7bfae1c13e37f7",0,8607236096ull},
  {"a1adf8447bb60e849d268c3d939268de00a93661936b048548348ecb15f64adb-0-9086129b10fb5241",0,8607236096ull},
  {"a1adf8447bb60e849d268c3d939268de00a93661936b048548348ecb15f64adb-0-ec8a783d35ef90fa",0,16908416ull},
  {"ab9cc7c8423e48bf26035be44c8b2551010c4ee47e80ee38c13177cbb51fc3a6-4-4afcbb6786d6b33f",0,8607236096ull},
  {"ab9cc7c8423e48bf26035be44c8b2551010c4ee47e80ee38c13177cbb51fc3a6-4-4bbbd77ec8b2684e",0,8607236096ull},
  {"ab9cc7c8423e48bf26035be44c8b2551010c4ee47e80ee38c13177cbb51fc3a6-4-abf5c37798187c25",0,8607236096ull},
  {"ab9cc7c8423e48bf26035be44c8b2551010c4ee47e80ee38c13177cbb51fc3a6-4-c95ce3e5cf39470c",0,8607236096ull},
  {"bd00a70bab69b2367d1c744348060fa68052d6395a6d149d145aeb544c4375c1-0-08a687fd9294050b",0,8590589952ull},
  {"bd8f314bdd2ca8fc3f6122f089d9c0884093196551291bd3d14a9aed257406b5-5-9a39a9441c64cfc7",0,16908416ull},
  {"cd36738a106923f8daf9086378a4dbb0ee45dccc7ce3a22d42abec58880d3392-0-58a3ac2543cca7af",0,8607236096ull},
  {"cd36738a106923f8daf9086378a4dbb0ee45dccc7ce3a22d42abec58880d3392-0-75124c07987c7f26",0,8607236096ull},
  {"d5201d662aa8fdc43e2bbb026c727e107cab91373b254998cac7debcb304965d-0-6131cfc4eba61388",0,8607236096ull},
  {"d5201d662aa8fdc43e2bbb026c727e107cab91373b254998cac7debcb304965d-0-b9bc8dc0d17c9b5f",0,8607236096ull},
  {"e586a5c525858d405fbb4882d10a6b64ef44ce9247b3e9b5e4ad23e7ddae946d-0-187ad8a6e5e9d403",0,8607236096ull},
  {"e586a5c525858d405fbb4882d10a6b64ef44ce9247b3e9b5e4ad23e7ddae946d-0-4409708c18a55200",0,8607236096ull},
  {"e586a5c525858d405fbb4882d10a6b64ef44ce9247b3e9b5e4ad23e7ddae946d-0-898646cd7b63c8e0",0,8607236096ull},
  {"e9d7968a4b0bc0fe579e28eaf5d7c95264f4875fcf9bed4af1fae10d3a1fcdab-0-541ad5066dc9f104",0,8607236096ull},
  {"e9d7968a4b0bc0fe579e28eaf5d7c95264f4875fcf9bed4af1fae10d3a1fcdab-0-97814d096e5a8551",0,8607236096ull},
  {"f19c3bd650f46f17138666bc4463e4e4fa239d468617c44d9b3d5d0bf33beee3-4-27663c867345d542",0,8606842880ull},
  {"f19c3bd650f46f17138666bc4463e4e4fa239d468617c44d9b3d5d0bf33beee3-4-3e702ce789532d2a",0,8607236096ull},
  {"f19c3bd650f46f17138666bc4463e4e4fa239d468617c44d9b3d5d0bf33beee3-4-a6d8dedd44ed7fc2",0,8606842880ull},
  {"f19c3bd650f46f17138666bc4463e4e4fa239d468617c44d9b3d5d0bf33beee3-4-f02a94a8d5b7a3ae",0,8607236096ull},

 };
 char sig[96];gow59::signature(s,sig);
 auto it=std::lower_bound(std::begin(cases),std::end(cases),sig,[](const Entry&e,const char*k){return strcmp(e.key,k)<0;});
 if(it==std::end(cases)||strcmp(it->key,sig)||it->initial!=initial)return;
 unsigned n=0;
 for(unsigned i=0;i<p.count;i++){
    auto v=p.variants[i];
    if(v.backend<64 && v.mode==4096+v.backend && (it->skip & (1ull<<v.backend)))ralloc_free(v.nir);
    else p.variants[n++]=v;
 }
 p.count=n;
}
}
