// SPDX-License-Identifier: MIT
#pragma once
struct gow53_policy {
 unsigned key[13];
 unsigned outstanding_sy,outstanding_ss,latency,issue,inputs,expensive,penalty,critical;
 unsigned move,extra,group,pass,load,phi,copy,alu;
};
static const struct gow53_policy profiles53[]={
 {{0},8,8,0,0,0,0,3,0,0,0,0,0,8,2,1,1},
 {{0,0,0,0,1,1,0,2,0,1,10,0,6},8,8,0,0,2,3,0,8,0,0,0,0,8,2,1,1},
 {{0,0,0,0,1,1,0,3,1,0,6,0,3},8,8,0,0,2,3,0,96,0,0,0,0,8,2,1,1},
 {{0,0,0,0,1,1,0,7,0,1,29,0,6},8,8,0,0,2,3,0,8,0,0,0,0,8,2,1,1},
 {{0,0,0,0,1,1,0,7,0,1,49,0,6},8,8,0,0,2,3,0,96,0,0,0,0,8,2,1,1},
 {{0,0,0,0,1,1,0,8,1,2,47,0,6},8,8,0,0,2,3,0,96,0,0,0,0,8,2,1,1},
 {{0,0,0,0,1,1,1,3,0,1,11,0,6},8,8,0,0,2,3,0,96,0,0,0,0,8,2,1,1},
 {{0,0,0,0,1,2,0,3,2,1,7,0,3},8,8,80,1,0,0,3,0,0,0,0,0,8,2,1,1},
 {{0,0,0,0,1,2,1,4,1,2,12,0,6},8,8,0,0,2,3,0,96,0,0,0,0,8,2,1,1},
 {{0,0,0,0,1,2,1,4,1,2,13,0,6},8,8,0,0,2,3,0,96,0,0,0,0,8,2,1,1},
 {{0,0,0,0,2,1,0,3,1,0,7,0,3},8,8,0,0,2,3,0,96,0,0,0,0,8,2,1,1},
 {{0,0,0,0,2,1,0,7,0,1,53,0,6},8,8,0,0,2,3,0,8,0,0,0,0,8,2,1,1},
 {{0,0,0,0,8,1,0,2,0,2,31,0,6},8,8,0,0,2,2,0,8,0,0,0,0,8,2,1,1},
 {{1,4,4,4,0,0,0,2,0,2,0,1,11},8,8,0,0,0,1,3,0,0,0,0,0,1,1,0,1},
 {{1,4,4,4,0,11,0,1,0,0,43,0,9},4,4,8,101186497,1,2,1,96,0,0,0,21,8,2,1,1},
 {{1,4,4,4,0,4,0,1,0,0,29,0,9},8,8,0,0,1,2,1,8,768,0,32,4,8,2,1,1},
 {{1,4,4,4,0,7,0,2,0,0,10,1,20},4,4,8,34076708,1,3,1,96,14,0,8,1,8,2,1,1},
 {{1,64,1,1,0,0,0,16,73,73,44,2,39},2,8,8,67117093,1,0,0,0,0,1,0,0,8,2,1,1},
 {{1,64,1,1,0,0,0,17,87,151,53,2,41},8,8,0,0,1,2,0,0,0,1,0,4,8,2,1,1},
 {{1,64,1,1,0,0,0,18,104,232,62,2,43},1,8,80,2,0,3,0,0,786432,1,0,0,8,2,1,1},
 {{1,64,1,1,0,0,0,19,127,319,71,2,45},8,8,0,0,0,0,3,0,0,1,0,0,8,2,1,1},
 {{1,64,1,1,0,0,0,21,155,411,80,2,47},8,8,0,0,0,0,1,0,14,1,0,0,8,2,1,1},
 {{1,64,1,1,0,0,0,8,21,22,0,40,23},8,8,0,0,0,2,0,0,2,0,0,0,8,1,1,3},
 {{1,64,1,1,0,0,2,14,1,0,37,5,10},1,8,0,2,0,0,3,0,0,0,0,0,8,2,1,1},
 {{1,64,1,1,0,10,10,34,1,41,239,2,15},2,8,8,67109379,1,3,1,8,0,0,0,32,1,1,0,3},
 {{1,64,1,1,0,10,2,6,0,55,107,1,23},3,2,16,100671745,1,1,0,8,14,0,0,0,1,1,0,3},
 {{1,64,1,1,0,10,3,23,1,40,158,2,13},8,2,8,67174432,0,0,1,0,14,0,8,1,1,1,0,3},
 {{1,64,1,1,0,11,6,33,39,254,397,2,18},1,4,8,33554691,1,3,1,96,14,0,32,0,8,2,1,1},
 {{1,64,1,1,0,11,6,33,40,254,397,2,18},1,4,64,100729090,1,3,0,96,0,0,0,16,8,2,1,1},
 {{1,64,1,1,0,11,9,35,41,303,473,2,18},12,8,0,0,0,0,3,0,768,0,256,16,8,2,1,1},
 {{1,64,1,1,0,12,1,10,0,2,175,3,30},8,8,0,67110790,0,0,3,0,14,0,16,0,1,1,0,3},
 {{1,64,1,1,0,14,6,28,163,204,527,2,20},8,8,0,0,0,3,0,0,2,0,0,0,1,1,0,3},
 {{1,64,1,1,0,14,6,30,196,240,611,2,19},8,8,0,0,0,0,0,0,2,0,256,0,8,2,1,1},
 {{1,64,1,1,0,14,6,30,200,256,683,2,19},4,8,8,133693952,1,3,1,0,14,0,8,1,1,1,0,1},
 {{1,64,1,1,0,2,0,0,0,52,71,1,5},1,4,64,33562660,1,2,1,0,768,0,32,4,8,2,1,1},
 {{1,64,1,1,0,2,0,12,0,5,75,2,5},8,8,0,0,0,1,0,0,0,0,0,0,8,2,1,1},
 {{1,64,1,1,0,2,0,12,2,5,76,2,6},8,8,0,0,0,3,0,0,0,0,0,0,1,1,0,3},
 {{1,64,1,1,0,2,32,17,0,4,174,1,6},8,8,0,0,0,0,3,0,768,0,16,0,8,2,1,1},
 {{1,64,1,1,0,2,7,14,0,4,83,1,9},3,4,0,67109829,0,0,3,0,768,0,64,0,8,2,1,1},
 {{1,64,1,1,0,3,0,7,1,35,27,4,10},12,8,64,262179,0,0,0,8,14,0,16,0,8,2,1,1},
 {{1,64,1,1,0,3,13,8,2,13,102,4,10},2,4,0,35,0,0,3,0,0,0,0,4,8,2,1,1},
 {{1,64,1,1,0,4,0,3,0,2,75,1,9},12,8,64,67631360,0,1,1,8,0,0,0,0,1,1,0,3},
 {{1,64,1,1,0,5,46,39,2,43,470,2,9},8,8,0,0,0,3,0,8,795406,0,64,16,8,2,1,1},
 {{1,64,1,1,0,6,5,4,0,2,159,1,19},8,8,8,67117190,0,0,0,0,14,0,32,0,8,2,1,1},
 {{1,8,8,1,0,0,2,2,3,32,19,8,8},1,8,0,0,1,1,1,96,0,0,128,0,1,1,0,3},
 {{1,8,8,1,0,3,0,1,4,7,1,1,7},3,4,64,256,0,2,1,8,0,0,0,0,8,2,1,1},
};
static inline const struct gow53_policy *gow53_policy_for(unsigned id){
 /* Dedicated pre-RA pressure and latency budgets. Keep the other
  * passes at their default settings. IDs are included in the IR3 key. */
 static const struct gow53_policy budget67[]={
   {{0},3,5,0,67634413,0,0,3,0,0,0,0,0,8,2,1,1},
   {{0},2,6,0,53497945,0,0,3,0,0,0,0,0,8,2,1,1},
   {{0},5,6,32,(158u<<19)|(7u<<11)|(29u<<3)|1,0,0,3,0,0,0,0,0,8,2,1,1},
   {{0},7,5,48,(136u<<19)|(2u<<11)|(10u<<3)|6,0,0,3,0,0,0,0,0,8,2,1,1},
 };
 if(id>=67 && id<71)return &budget67[id-67];
 return &profiles53[id<sizeof(profiles53)/sizeof(profiles53[0])?id:0];
}
#ifdef GOW53_NIR
static bool feature53(nir_shader*s,unsigned *key) {
 bool cs=s->info.stage==MESA_SHADER_COMPUTE;
 if(!cs && (s->info.stage!=MESA_SHADER_FRAGMENT || !s->info.fs.uses_discard || s->info.fs.uses_fbfetch_output || s->info.outputs_written)) return false;
 unsigned tex=0,txf=0,lod=0,loads=0,eq=0,sel=0,mul=0,store=0,add=0;
 nir_foreach_block(b,nir_shader_get_entrypoint(s)) {
   nir_foreach_instr(ins,b) {
     if(ins->type==nir_instr_type_tex){
        auto op=nir_instr_as_tex(ins)->op;
        tex+=op==nir_texop_tex; txf+=op==nir_texop_txf; lod+=op==nir_texop_txl;
     } else if(ins->type==nir_instr_type_alu){
        auto op=nir_instr_as_alu(ins)->op;
        eq+=op==nir_op_ieq; sel+=op==nir_op_bcsel; mul+=op==nir_op_fmul; add+=op==nir_op_iadd;
     } else if(ins->type==nir_instr_type_intrinsic){
        auto op=nir_instr_as_intrinsic(ins)->intrinsic;
        loads+=op==nir_intrinsic_load_ssbo;
        store+=op==nir_intrinsic_bindless_image_store || op==nir_intrinsic_store_ssbo;
     }
   }
 }
 const unsigned v[]={unsigned(cs),cs?unsigned(s->info.workgroup_size[0]):0,cs?unsigned(s->info.workgroup_size[1]):0,cs?unsigned(s->info.workgroup_size[2]):0,tex,txf,lod,loads,eq,sel,mul,store,add};
 for(unsigned i=0;i<13;i++)key[i]=v[i];
 return true;
}

static unsigned gow53_select(nir_shader *fs) {
 unsigned key[13];
 if(!feature53(fs,key))return 0;
 for(unsigned i=1;i<sizeof(profiles53)/sizeof(profiles53[0]);++i){
   if(i==38){
     /* Do not run the retired texture movement and grouping pass. */
     if(!memcmp(key,profiles53[i].key,sizeof(key)))return 67;
     continue;
   }
   const auto &policy=profiles53[i];
   if(memcmp(key,policy.key,sizeof(key)))continue;
   if(unsigned x=policy.pass){
      if(x&1)nir_opt_licm(fs,nullptr);
      if(x&2){nir_opt_loop(fs);nir_opt_if(fs,(nir_opt_if_options)0);nir_opt_dead_cf(fs);}
      if(x&4){nir_opt_sink(fs,(nir_move_options)(nir_move_alu|nir_move_copies|nir_move_comparisons));}
      if(x&8){nir_opt_sink(fs,(nir_move_options)(nir_move_load_ssbo|nir_move_tex_load|nir_move_tex_sample));}
      if(x&16)nir_opt_move(fs,(nir_move_options)(nir_move_load_ssbo|nir_move_tex_load|nir_move_tex_sample));
      if(x&32)nir_opt_group_loads(fs,nir_group_all,32);
      nir_opt_cse(fs);nir_opt_remove_phis(fs);nir_opt_dce(fs);
      nir_validate_shader(fs,"gow53");
   }

   if(policy.move)nir_opt_move(fs,(nir_move_options)policy.move);
   if(policy.extra)gow51::run(fs);
   if(policy.group)nir_opt_group_loads(fs,nir_group_all,policy.group);
   static thread_local unsigned messages;
   if(++messages<=100)fprintf(stderr,"GOW53 schedule=%u\n",i);
   return i;
 }
 return 0;
}
#endif
