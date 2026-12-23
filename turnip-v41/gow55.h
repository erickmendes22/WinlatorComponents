// SPDX-License-Identifier: MIT
#pragma once
namespace gow55 {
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
         auto b=nir_builder_at(nir_before_instr(ins));
         auto *delta=nir_build_deriv(&b,x,bit==1?nir_intrinsic_ddx_fine:nir_intrinsic_ddy_fine);
         nir_def_replace(&sum->def,delta);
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

static bool feature55(nir_shader*s,unsigned *key) {
 bool cs=s->info.stage==MESA_SHADER_COMPUTE;
 if(!cs && (s->info.stage!=MESA_SHADER_FRAGMENT || s->info.fs.uses_discard || s->info.fs.uses_fbfetch_output || s->info.fs.color_is_dual_source)) return false;
 unsigned blocks=0, shuffles=0, arithmetic=0, samples=0;
 unsigned tex=0,txf=0,lod=0,loads=0,eq=0,sel=0,mul=0,store=0,add=0;
 nir_foreach_block(b,nir_shader_get_entrypoint(s)) {
   ++blocks;
   nir_foreach_instr(ins,b) {
     if(ins->type==nir_instr_type_tex){
        auto op=nir_instr_as_tex(ins)->op;
        ++samples; tex+=op==nir_texop_tex; txf+=op==nir_texop_txf; lod+=op==nir_texop_txl;
     } else if(ins->type==nir_instr_type_alu){
        auto op=nir_instr_as_alu(ins)->op;
        ++arithmetic; eq+=op==nir_op_ieq; sel+=op==nir_op_bcsel; mul+=op==nir_op_fmul; add+=op==nir_op_iadd;
     } else if(ins->type==nir_instr_type_intrinsic){
        auto op=nir_instr_as_intrinsic(ins)->intrinsic;
        shuffles+=op==nir_intrinsic_shuffle_xor; loads+=op==nir_intrinsic_load_ssbo;
        store+=op==nir_intrinsic_bindless_image_store || op==nir_intrinsic_store_ssbo;
     }
   }
 }
 const unsigned v[]={unsigned(cs),cs?unsigned(s->info.workgroup_size[0]):0,cs?unsigned(s->info.workgroup_size[1]):0,cs?unsigned(s->info.workgroup_size[2]):0,tex,txf,lod,loads,eq,sel,mul,store,add,blocks,shuffles,arithmetic,samples};
 for(unsigned i=0;i<17;i++)key[i]=v[i];
 return true;
}

// Structural NIR signatures only. Unrecognised variants keep the base policy.
static unsigned gow55_select(nir_shader *fs,unsigned lanes50) {
   unsigned key[17];
   if (!feature55(fs,key))return 0;
   struct entry55 {unsigned sig[17]; unsigned flags;};
   static const entry55 policies[] = {
      {{0,0,0,0,0,3,13,15,2,16,152,1,12,16,0,558,17},8192},
      {{0,0,0,0,11,0,0,29,21,123,358,0,45,37,12,1149,11},18432},
      {{0,0,0,0,11,0,1,39,22,119,328,1,49,46,12,1115,12},19455},
      {{0,0,0,0,12,0,0,1,7,23,168,0,0,10,6,433,12},20480},
      {{0,0,0,0,12,0,0,7,8,47,246,0,0,16,18,611,12},17407},
      {{0,0,0,0,14,0,0,2,8,35,244,0,0,19,12,632,14},18432},
      {{0,0,0,0,14,0,0,29,21,120,361,0,45,37,12,1163,14},24576},
      {{0,0,0,0,14,0,1,39,22,109,377,1,49,52,12,1230,15},4120},
      {{0,0,0,0,15,0,0,2,7,27,259,0,4,13,6,649,15},18432},
      {{0,0,0,0,16,0,0,2,9,47,237,0,0,22,18,611,16},16384},
      {{0,0,0,0,17,0,1,39,22,112,411,1,49,49,12,1326,18},17407},
      {{0,0,0,0,18,0,0,1,7,19,222,0,0,13,6,564,18},20480},
      {{0,0,0,0,18,0,0,2,8,39,205,0,0,16,12,539,18},16384},
      {{0,0,0,0,2,0,0,1,7,19,86,0,0,4,6,221,2},16384},
      {{0,0,0,0,2,0,0,2,7,23,90,0,0,4,6,235,2},18432},
      {{0,0,0,0,21,0,1,43,22,120,533,1,49,64,12,1620,22},21503},
      {{0,0,0,0,22,0,1,39,22,109,447,1,49,55,12,1410,23},2848},
      {{0,0,0,0,22,0,1,40,18,125,423,1,49,46,12,1363,23},2848},
      {{0,0,0,0,23,0,1,39,22,114,462,1,49,58,12,1482,24},16408},
      {{0,0,0,0,26,0,7,43,17,138,566,1,49,69,18,1775,34},1048},
      {{0,0,0,0,27,0,1,49,18,121,580,1,49,67,12,1794,28},2072},
      {{0,0,0,0,3,0,0,2,7,23,90,0,0,4,6,235,3},16384},
      {{0,0,0,0,3,0,0,2,7,26,93,0,0,4,6,244,3},24576},
      {{0,0,0,0,30,0,1,52,31,154,602,1,55,61,12,1881,31},23551},
      {{0,0,0,0,4,0,0,2,7,26,101,0,0,4,6,255,4},25599},
      {{0,0,0,0,4,0,0,2,7,27,102,0,0,4,6,264,4},22528},
      {{0,0,0,0,5,0,0,1,7,19,107,0,0,4,6,263,5},20480},
      {{0,0,0,0,5,0,0,2,7,26,109,0,0,4,6,288,5},25599},
      {{0,0,0,0,5,0,0,2,7,26,97,0,0,4,6,251,5},21503},
      {{0,0,0,0,5,0,0,2,7,26,98,0,0,4,6,252,5},25599},
      {{0,0,0,0,6,0,0,1,7,28,124,0,0,4,6,316,6},31743},
      {{0,0,0,0,6,0,0,2,7,27,122,0,0,7,6,329,6},16408},
      {{0,0,0,0,6,0,0,2,7,29,104,0,0,4,6,272,6},18432},
      {{0,0,0,0,6,0,0,2,7,32,116,0,0,7,6,319,6},25599},
      {{0,0,0,0,7,0,1,14,2,3,91,0,0,4,0,219,8},856},
      {{0,0,0,0,8,0,0,4,8,40,225,0,4,16,12,609,8},18432},
      {{1,64,1,1,0,0,0,21,131,411,80,2,39,32,0,1161,0},6144},
      {{1,64,1,1,0,0,10,168,47,228,1113,17,214,281,0,3986,10},1880},
      {{1,64,1,1,0,10,10,34,1,41,239,2,15,19,10,761,20},856},
      {{1,64,1,1,0,10,3,23,1,40,158,2,13,16,10,536,13},856},
      {{1,64,1,1,0,11,6,33,39,254,397,2,18,42,0,1292,17},1824},
      {{1,64,1,1,0,14,6,28,163,204,527,2,20,85,0,1636,20},3071},
      {{1,64,1,1,0,14,6,30,196,240,611,2,19,97,0,1890,20},7167},
      {{1,64,1,1,0,14,6,30,200,256,683,2,19,106,0,2050,20},3071},
      {{1,64,1,1,0,5,46,39,2,43,470,2,9,78,0,1451,51},48},
      {{1,64,1,1,0,6,5,4,0,2,159,1,19,7,0,488,11},2096},
      {{1,8,8,1,0,0,2,2,3,32,19,8,8,13,21,238,4},24},

   };
   for(const auto& p:policies) {
      if(memcmp(key,p.sig,sizeof(key)))continue;
      if((p.flags&16384u) && lanes50)gow55::fold(fs);
      if (unsigned x=p.flags&16383u) {
      nir_opt_peephole_select_options opts55={x&255u,bool(x&256),bool(x&512),false};
      if(x&1024) nir_opt_sink(fs,(nir_move_options)(nir_move_alu|nir_move_copies|nir_move_comparisons));
      if(x&2048) nir_opt_move(fs,(nir_move_options)(nir_move_load_ssbo|nir_move_tex_load|nir_move_tex_sample));
      if(x&255u) {
         for(int n=0;n<3;++n) {
            if(!nir_opt_peephole_select(fs,&opts55))break;
            nir_opt_remove_phis(fs);
            nir_opt_dead_cf(fs);
            nir_opt_if(fs,(nir_opt_if_options)0);
         }
      }
      if(x&4096)nir_opt_group_loads(fs,nir_group_all,64);
      if(x&8192)nir_opt_group_loads(fs,nir_group_all,512);
      nir_opt_cse(fs);nir_opt_remove_phis(fs);nir_opt_dce(fs);
      nir_validate_shader(fs,"gow55");
   }

      static thread_local unsigned seen55;
      if(++seen55<=96)fprintf(stderr,"GOW55 NIR policy=%u stage=%u\n",p.flags,unsigned(fs->info.stage));
      return p.flags;
   }
   return 0;
}

// SPDX-License-Identifier: MIT

namespace gow59 {
static void signature(nir_shader *s,char key[96]) {
 unsigned b=0,n=0; uint64_t h=14695981039346656037ull;
 nir_foreach_block(block,nir_shader_get_entrypoint(s)) {
   ++b;h=(h^0xffffffffu)*1099511628211ull;
   nir_foreach_instr(ins,block) {
     ++n;unsigned v=unsigned(ins->type)*65536u;
     if(ins->type==nir_instr_type_alu)v+=nir_instr_as_alu(ins)->op;
     if(ins->type==nir_instr_type_tex)v+=nir_instr_as_tex(ins)->op;
     if(ins->type==nir_instr_type_intrinsic)v+=nir_instr_as_intrinsic(ins)->intrinsic;
     h=(h^v)*1099511628211ull;
   }
 }
 for(unsigned i=0;i<32;++i)snprintf(key+i*2,3,"%02x",s->info.source_blake3[i]);
 snprintf(key+64,32,"-%u-%016llx",unsigned(s->info.stage),(unsigned long long)h);
}
static void apply(nir_shader *fs,unsigned x) {
 if(!x)return;
 auto loads=(nir_move_options)(nir_move_load_ssbo|nir_move_load_ubo|nir_move_load_global|nir_move_load_input|nir_move_tex_load|nir_move_tex_sample|nir_move_load_image);
 unsigned g=x&127, n=(x>>7)&127;
 if(g&16)nir_opt_move(fs,loads);
 if(g&32)nir_opt_sink(fs,loads);
 if(g&64)nir_opt_move(fs,nir_move_all);
 if(g&7)nir_opt_group_loads(fs,(g&8)?nir_group_same_resource_only:nir_group_all,4u<<(g&7));
 if(n&1){nir_opt_comparison_pre(fs);nir_opt_intrinsics(fs);nir_opt_algebraic(fs);}
 if(n&2)nir_opt_rematerialize_compares(fs);
 if(n&4)nir_opt_move(fs,(nir_move_options)(nir_move_load_ssbo|nir_move_tex_load|nir_move_tex_sample));
 if(n&8)nir_opt_group_loads(fs,nir_group_all,128);
 if(n&16)nir_opt_sink(fs,(nir_move_options)(nir_move_alu|nir_move_copies|nir_move_comparisons));
 if(n&32){nir_opt_peephole_select_options o={64,true,true,false};
 for(int j=0;j<3&&nir_opt_peephole_select(fs,&o);++j){nir_opt_remove_phis(fs);nir_opt_dead_cf(fs);nir_opt_if(fs,(nir_opt_if_options)0);}}
 if(n&64){nir_opt_algebraic_late(fs);nir_opt_shrink_vectors(fs,false);}
 if(x&16384)nir_opt_move_to_top(fs,nir_move_to_top_input_loads_simple);
 if(x&32768u)nir_opt_gcm(fs,false);
 if(x&65536u)nir_opt_gcm(fs,true);
 if(x&131072u)nir_opt_licm(fs,[](nir_instr *i,nir_loop*,bool){return i->type==nir_instr_type_alu;});
 if(x&262144u){nir_opt_loop(fs);nir_opt_loop_unroll(fs);}
 if(x&524288u){nir_opt_phi_to_bool(fs);nir_opt_if(fs,nir_opt_if_optimize_phi_true_false);nir_opt_remove_phis(fs);}
 if(x&1048576u){nir_opt_copy_prop(fs);nir_opt_shrink_vectors(fs,true);nir_opt_constant_folding(fs);}
 nir_opt_cse(fs);nir_opt_dce(fs);nir_validate_shader(fs,"gow59");
}
}



// POLICY59: exact source digest and lowered opcode sequence; otherwise no change.
namespace gow59 {
struct Entry{const char* key; unsigned mode;};
static const Entry table[]={
    {"0023a4d48f7d23879cd5d423dfe4ae468e09b7bedbcfef6f6e3e6b119b1b9d4c-0-74a114a1ed8d9b50",4096},
    {"058adf843727785451de4ffb8cc4883174cb936dfb757596528a053a19b2e6a1-0-16e0eb02026a9ed1",64},
    {"07dc737d0454fa0e4e2e0ff490d107aaf1bd4ac5036f92421d91a1f3c1768d44-0-18e8cfcb9b63dc04",4},
    {"08537118a674562facfebf45dc728cee69a116835bcf2729ac82431c17ca2330-0-a1684625643504f6",16},
    {"0b1967c4671ba07bd90ffc80657bc2af025953d61d4db3f7b1128f57bcb7e1f1-0-cddf44e310c98de7",4096},
    {"0c97de863e615ccccfab436d889d86541adcb4fc864c61657fccd1ab84bf9db2-5-387f8b16efb75fbb",4096},
    {"1485af599aa4f9dc156178bafb5401b979466f99ed0e0ee8fc3b8dfdf2804674-4-6c7c0e46deaa5727",65552},
    {"155546d0a05a0339e34853fb416a480988eb79c64d47eccba4ab5284660f9fdd-0-53dfdd6b84c7e504",4},
    {"1a50376e0bbd6bcae668b1518cb9dcd3e5d9eb6e0822b3ff94463b27e1673859-4-3d33c17fd28582d5",36},
    {"1adeb5827c7ee8b93089e7cbb1fec2b2d932ce802a336d32f65759448b80eabc-0-7bb898a3209f7b77",64},
    {"1bc78ee2e9413a0242c38cf67d27f52b02bb3efda9fc991daf01e943e25a87aa-4-4353afb64ab95083",65536},
    {"1c3afe94c0de9a51b1e14f215dd1f5a5dd9fef47b808d5c6e0211ffa51ffd31c-0-d197d9e7f6fc68df",64},
    {"1cc15def6ff6ec1cd5291d51be1367c6ea16880d585e5dcc3f88cf2fc1b14a0f-0-a564828061b19c82",4},
    {"206f07ff859bc9c7f7f8366abb3f877928ee15df69afd6c34117249a60076b97-0-4aa3c26a9e3e4b18",4},
    {"25119a4e45b32075e41ee53dbc123659c029d00d7dacbd7f59da1c0589054744-0-21d133a76468526f",4},
    {"27ba1d21bdb0681f31b93285d46035144ae83e387283fb60bbfb1cdbbee17a11-4-c60bbaca70865550",32},
    {"2dbcda33829acc26cdebb5eb2f52a55675c227d193183c76ca9b467ac4663c1a-0-885df28078d71adc",4},
    {"2dca7bcfd4451f502ae9cbee77e3a6a0920b61a0342c55f428184902cc95ea17-0-37363357b66eb5ae",4},
    {"2df32e77669065fa4272a487c7d4e1764deffa482285d1bb76a82df2083a556b-0-73400c301ec929c7",16},
    {"30ec70ac5fecd09beed4ae0c1b4a7773fe74b11f4745288542e0d3bdf9de643d-0-f2acd053273af2ec",4},
    {"312f2dc91228ab97bd4985ce8252937928d52aee52a25a3a423291bb1ae995cd-0-d46fe09fdff327cf",64},
    {"32e516bcc7db86f8d50a4cd2cddab3857935bc05b7611467d888a6fc6b3a511e-0-cce3ad50668b4670",4},
    {"369fe72b99f606754aa8ea7a9c685dc24c6b0e89647646207fe5eaaf3a46a4c0-0-ebf9ebb00a7db7fb",5120},
    {"37553bc990f59389a8d82074ded4f1c50700651808a0f47daaba266b26757425-4-13332db615be2fd1",16256},
    {"3b5c527fa9d4b9b55a3d91459b961779e5de9eac68dbe7dff47409f9b3a2fddc-5-a21cc74668142240",66},
    {"3cd12e3d1202d44e5d4b8d895bebbe5ff31033e9853ba92ed72c98b1036ef4b1-0-a564828061b19c82",4},
    {"3cfced4be811e686620c42f29c4d26ce67680b06fab53b383a934b688c2633a5-0-595956709f9e0e8d",64},
    {"4013b89cfaa014884cb2d0ca5d5f74deef870024ef325f77c16fbd147d19f18c-0-20fc39248ebd2fa0",4},
    {"47ba8da058368c901549c3a1a1ee25825382055b3d12ba8c066b9fa851c1e439-0-e45cf9c21d70e659",64},
    {"483ccd948004c3cb37392900fa8e49c858d7cc2e99eeed479b8931f68fd1bd29-0-7c1f75e8e837cae0",4},
    {"49e087cc67f1f7a7b859d35a30c714f4595d448d12bead9ddd71614c161f2cd1-0-6aa50607c851ca34",4},
    {"49e8c6db495b0b7789477e255912c8ea68ef58f018489e3827717cbfca11ff5f-0-b433f94273eaa3db",5120},
    {"4d2774909b70f63d885d9e49f1bec04511c4926fd3834e8fe92dcf79fe103a23-0-20cf76dcbf87e6b5",16},
    {"4d2b5edcf70d03d4edfea5bc9b05f20b071ff46308659e3275f9a241f8a85150-0-41e577c631e440fc",4},
    {"4ef1b209a1f3a4ae23f46c10cbd0d38aebeafd80e6839d71dd2b702f91f47877-0-ca8f27320cb245c0",4096},
    {"4f2aa6cc8f2629e77d8b0722e003e46f3d5ca45c37845bed48cffe6664f90c59-0-2e4ebd3379049468",4},
    {"4f77762b7494bc502adbbb5b5e18c7310e9a87653a05ddf50ef0808809c16a06-4-95ff4078b7a5ed24",1},
    {"5993c4c6ddfe3c1f77674d8656f44e7458ed4da60c4e49494a6547564496ff2f-0-fcb52948c724fff1",16},
    {"59b1c851117a5f08848ac0771f779cd2a79990f8bd7ad7d9d0f96c3aa5e72d3b-4-8505a7d2e42f79a2",16256},
    {"59c235c6a35768d74d8a207844c642cbd06e3785e0b2859de183db929ef54140-0-7f61a80b2c0437a5",16},
    {"59dc70ebe81af173d43507da735921dd3c86cdc98afb35006b986501c78fee74-0-a8c0f3846b38ddad",5120},
    {"59f40c6bc6b3d21c60e2c1ae87e579504fb8878deb00d1c6d738b9724c5c4528-0-34a6e36fd87f78bc",4},
    {"5a14b7aaef6f405c4ca841124ada976392ceeaeeae07026246cf30ea9e5f93c4-4-eadd26d89f320c36",66},
    {"5afa834915ed996241e00a3f5fb2eef24aa42fc94c1adadfc05ae5c1919997fc-0-3d1a3f698209703c",4},
    {"5f136c2c29cb53ee3be415692fde86ac50a33be42633330f37dbab2bde8f6c7c-0-d69c71dbd028ee5a",4},
    {"62412847040105164e96aebc0e05b9f17dd63cd6429a6183f4272d03225e4cd2-0-980e23468fe6c400",4},
    {"62c51c710de62c525597b27154c2ade70c05fc5fbb8f34d211102f9a4b9b5229-0-2e4ebd3379049468",4},
    {"6deb679e05d778206c8e6405fbfeb5e5e83821c21c5a6260c805e587754838c9-4-befdb46c905c2621",64},
    {"6fb7a86c0b1416e84710edfbf2fd3722dab809d89ba28a2d76f171cc3e7bedbd-0-ebf9ebb00a7db7fb",5120},
    {"7278231774ad94662935ac5e68686114abecd146b7d3955f613da9ee308ccbd1-0-f144e0091050fff7",64},
    {"76a5159741e35685b6f0d4d0e615eb8b2469026b9815f6b24e910065d27b6390-0-31a47ce704b0bb93",16327},
    {"7ad382ad11d980dfb9b05622b3f0aaf637cf824ca7354d3bdb01bf9203fed46a-0-1e119cf684fdf618",4},
    {"7ada44cac522292e1be5659300aaeed3fc54801e844e9c8fe06589cd5f196e16-0-1e5bcfcb6f4ed604",4},
    {"7c2c4811022546498c40810b6027774cfb60ab17b0687803ba65769b23819803-0-a94b7a2f569d81ac",4},
    {"7c72dcb61456f5ed55aae62e73120dbdc85307ba8e7890a20e478d2d09fb2c86-0-692dd4885ed4c631",64},
    {"7d05f9dd8539d535f6a4321f9284205cfcab8e8358c44c1a590eb55dcca840a4-0-ee4598cbdcfc3307",4096},
    {"7e68b94d7ae48f437deb56202adc7e74bcef6564c0c9c4859aafd5598da70996-0-42cbfdabb76695f1",4},
    {"7f1479111daf7b7e18c1c6ec07a9b0a24534a7f5d4c366a3b9b4be9995aeaed1-0-8548e6d908d40dad",16},
    {"8aba3a3084d2439fa0a0c2fc3f2ce87986e58f98d00546e892e9eab602ddbdb0-0-b9b8be8f853568d8",4},
    {"8acd1c91f4682fa13dd633932d551948083ba295ddd7b0cbe3d98ca3e33f1dcc-0-5a09e29b6831ea8a",4},
    {"8bbeed1c98d8a13f0b2d6911f9941ad40fb61f3b8aabdbb9862ef40797eca380-0-449e3110e07b7fc2",4},
    {"8f21d3b7e5746dbee384e2ce64549cb2c0dde8177cd9f6a0476fb4cfecbbc1ce-0-425dae28df9147c4",4},
    {"8fad9ec9ec72537acc29d8ebe2727f3dfc9fe5e5e22e4d958fcc9d04162b5f7e-4-cf4fc9afdcde48f2",65536},
    {"9013b500d35c71260d62d05ee8ef85942aa7855dc24635519f9dad8f307cb882-0-d863863c057fecbc",4},
    {"90e17fc4f4bb89be57b88929097b64acc4542805ecfc562b9586db2ce9a02e51-0-5ec7febeb3d8e55b",4},
    {"9101d523e73158df752b8a7867a1de03f7de555390db073484ab3d1277f6172b-4-d5ab624ec50c99fa",71},
    {"9651cbc015ecadc9e887494442cbb16e259e82105c075c0075407d19bfdffcb7-4-8121de6a4b903b77",12288},
    {"9978ab6f26daf66038fd08987d450d66ef6f2f5f5b31fb9272f1d28116b7c117-0-da698d92e3c59069",64},
    {"9aaff2c7d583315cdd721a0c360bcd91c922ebef01acb833b6b7bfd1ae5bf007-0-7887d3f4e2ec48b8",4096},
    {"a01d87c7c08db3d8d476b5f88f5c30b0c2ef461e730d560fd9be63650f134e58-0-0e43cc200581c745",4},
    {"a03a0e378c37512ad0d64d87ef03bf8f7469a958ce30c27cb1f631293912d0ec-0-326b4c20da3ad6cc",4},
    {"a116e9654a5a64e8655d9c72b84e022ceda0b8a1e6f8d3c88336ff2d24b94fe3-0-56557089c2901c81",64},
    {"a15528d9be3dd8968cba7a6ce5e6b903985d0409fa286f60935b65166aad8d83-0-f0bea68120e32e5f",12288},
    {"a49c4081be4b307a1a189a1b84bf02248705536e7f383bf90dbf160849d20b9f-0-280467bc785591a2",4},
    {"a75fbfbe746e3cf23f56f6b23c24918646983166ce5e330f6ac3a3fc03dd282d-0-e648044ab807f23a",4},
    {"a88b293d7c32f94bb80ff99cd9bb3fd8d87d8815281064fb4bb39f7d31ce56bb-0-17f9b16f35729aa2",4},
    {"a89f28d42e0ad6ad1da6838c72562a002003c7691b2060c8e5eb1595bf7cd6c1-5-3412742d059b6673",4096},
    {"a900e87b4d11309d0665dce80521dc68fc75d7149b46e1db543104178df929ae-0-fd73b20061cf79b2",4},
    {"aacea465717de05459e8ce2a2f96d4f3decbf0e97c80b26adc17d5fb574bc14d-0-5b784384cc2bd717",64},
    {"abccb94559ed80dc0ddc8dde3c68656ea0bed71b3bf01aa9c18fb45078c3b32f-0-21509319c71a916e",4},
    {"af4db787034d46c40049f81379c6167ba00637b380e93ba7d619aa605e71ec8f-0-933e47271430184c",4},
    {"b06f418b3c78e1fc3a1d023caab9f3b1e536b2b76e4ff29e2ebf4bc43dfadbdd-0-c3892200ae98a7c8",4},
    {"b476f29e03010eadd9b92d635184d25c3a0d794f3f32ebfe1a4d65bfbb073443-4-cba065922858932c",12288},
    {"b4ca8e7dd7af7093c15781623402676bff779d229362c1d986b927a97170b229-0-9e43d8e2be1be366",4096},
    {"b7a301d645a7e4a4e2ea5655221cb09ea86ac80d221bc3fb477a543e7485a1e2-0-ed93e1599e59beea",4},
    {"b7d5e57de971f14154bfa8ee39a743c25708d839f26ca48404fc12710030e1a7-0-fa958abea52932d6",1},
    {"b7f162aa8d349a84a34ba4bc1cb308ff3c4007bfd1d905100d086867065b824d-0-2301aec75e42c61d",16327},
    {"b9b99f059c4ba2eaf2d71a74272b18f0f6fbb05affc37c3389bde27ea60c3e53-0-d542083d7d364a64",4},
    {"bb1cb8060fe6e467ceb579b5893cf47fa1c9224c42bb68441e15339f072a4e57-4-acd88cc8bb70ebcf",64},
    {"bb779b5f1b15f3c070e3bb6b538b0d4f4e60581ed68a5a25aa3d599334d09d8b-0-8818f1b1f98d944b",64},
    {"c2311bc665370d4752daa67584b8e3123ad99368eaa79ea9e0286043b082a459-0-8f0bb30f92f02415",64},
    {"c35958218c2eb6799fa0e5200210614a0eda00fdfa9bf8de9a26f2dbc3bbdaf7-0-5c6ff0d5d086189e",4096},
    {"c5af48454c85f7340eb4d4eb5c89532c47d8cc921b0897c2a38e6b7209282534-0-bd9968738c688da9",64},
    {"c96c6dab54ddb0d0574e0ca74206c547e01bd53ea9abc9fb0486aa794bbf2c7b-0-f8057c4b9cb1c100",4},
    {"cc10ec5b64a852c2039ba589c2e67ab6aa64c7ece526b659ba353aba4f080478-0-fff93c7c14a84906",4096},
    {"cc20937a6e45dacc17aa95f1de6926050032522f090d90bb4fdfc588b1252cbe-0-3b1dac64ec46ea9f",64},
    {"cf6b81be38acaf82a83a6b6b251996278bfb76c11fccecc76c7996f54001910b-0-269daf2f576dff6d",64},
    {"d09064fd805a06785f22365998694e7345207c072e1abbd65c7dbb13d668b375-4-8121de6a4b903b77",12288},
    {"d125bcc4b846b503301e050bfd97d2c763c1e8a13466316e1b15b79c84e1adac-0-049f6c80bc03db2f",16},
    {"d4bfa812f9b25b731380e7540f36c0040e3e8f121a015a292e15df6f3b6afe8e-0-5ba82d7bfdd62a9e",4},
    {"d4de1443524636413965163a061703ccd9709ba1140107d5f4dd322186ff6d56-0-9e024ba08f69de72",4},
    {"d692276adc2a2b82c7d6e0e1b7f9c96a90929af78a5be7547dd133b5e9398e85-5-4dfac2c0fd2c8453",4096},
    {"d7879eb726787373c7f9f60edb9a3431f01bcc67d4445379f09ffb2f518d7f42-0-9b68943c99fd49f9",64},
    {"d97d4c879820b5e46c192145428e0917c808062f60598d226d4007e81c889871-0-4a13bc8c9ebfdef8",4},
    {"da84ffa87cdd137e0445d1502305aca3d3ee89ea83b12e9b690c030be2d184fc-0-9408845ce56c135e",4},
    {"db4a386243a07b0ffa2d8b2bd3b42a091469a568dd9fc777fdbf82dfe6f63b02-0-be658f07cf9f2cd3",16},
    {"e1667225559dc6e7f5ca710ba98f133023a32e4a1e672954820f9c0cb4e9b475-0-21f59a22b16c7f94",4},
    {"e3a67562fac466ab4530779845b1ff9bf680205b87f45fe495d5ac888e6fa640-4-e92fd52829f79065",1024},
    {"e5c63dba771d050380f25565dd96fa773b5948233fefbdeaa4e270f247fd96c5-0-5ba82d7bfdd62a9e",4},
    {"e9de1290d6f4685e4d84e40e5a323eba5719c880800d48573aa2a32cfb4c9432-0-2159526d2354ed65",64},
    {"e9e80fd5f34e22771bf1c72e094668887beb7972371137e8a641eb50f0e2218d-0-f5dfac4b31c1f3f3",4},
    {"e9f70a859c4ca824e249df88fc866a041f48534cdaf46d6571590034e0b73709-0-e0683ba961c3b687",5120},
    {"ea63d94d0f7bfac4f42caf803d7eceb2d2b6c9eae2318c74f9496942c3c830db-0-3e087192b6881ebe",4},
    {"ec903db5fd93aac91d20ff8281a1ce4fc589ab794892f2155dce4e663e47f7db-0-efdf6905a90f4e99",4096},
    {"ed999a73d10a32c58388128566344c12a320408a404d65004533892dc5ec087f-0-88bfbddf1153383f",64},
    {"eeb82b3187c407cfa3c8d34189e8eae87a00acc84b9aaab2568b6a0ef7ae65f2-4-2b2b801b2e3aac4f",8192},
    {"f5078564be6ac1239c463fe08a490e9570dbb8fc08a5c9eaf5e2c8a6000ac22d-0-5a380242247b2b70",4},
    {"f99d6260bfb38c207f2e94a802921a5d58f2d0a159b7f105efcf525ea0eab279-0-ef2429b0beb201c8",66},
    {"f9b8cbf2b9323b0e01703dd0aa2af52df34d37ea9d2f5a6c0c30405919f155b8-4-3848914c6312789a",12},
    {"f9ea7c55dc8d6d226b774866a06eea22acd7e2b24f9534312476ec1ab3682fd0-5-54324e81a50c0af4",73728},
    {"fd91edeba00f7dd31fab3e26a37e8a21e16229b41347ab4ffc288b1dc8ebd45c-4-bf8ba58cb289df3f",16},
    {"fe7dffa36f24b9a2d0a1a68bbcc46823d57c3e5350cc23f3e804acc6e568c4a6-4-f53c43a5b0b831a3",8064},
};
// R60: distinguish source, stage and lowered NIR mismatches without
// weakening the exact policy or applying an untested mode.
enum class Reject60 : unsigned { Hit, Source, Stage, Lowered };
struct Match60 { unsigned mode; Reject60 reason; };
static Match60 lookup60(const char *key) {
 unsigned lo=0,hi=sizeof(table)/sizeof(table[0]);
 while(lo<hi){
   unsigned mid=lo+(hi-lo)/2;
   if(strcmp(table[mid].key,key)<0)lo=mid+1;else hi=mid;
 }
 if(lo<sizeof(table)/sizeof(table[0]) && strcmp(key,table[lo].key)==0)
    return {table[lo].mode,Reject60::Hit};
 const char *sep=strrchr(key,'-');
 if(!sep || sep<=key+64)return {0,Reject60::Source};
 const size_t prefix=static_cast<size_t>(sep-key)+1;
 bool source=false;
 for(const auto &entry:table){
   if(strncmp(entry.key,key,64)!=0)continue;
   source=true;
   if(strncmp(entry.key,key,prefix)==0)return {0,Reject60::Lowered};
 }
 return {0,source?Reject60::Stage:Reject60::Source};
}
static inline unsigned select(nir_shader *s){
 char key[96]; signature(s,key);
 const auto match=lookup60(key);
 if(match.mode)apply(s,match.mode);
 return match.mode;
}
static unsigned select60(nir_shader *s,bool full){
 char key[96]; signature(s,key);
 const auto match=lookup60(key);
 static thread_local unsigned counts[4]{};
 static thread_local unsigned calls=0;
 const unsigned reason=static_cast<unsigned>(match.reason);
 ++counts[reason];++calls;
 // All known-source or exact hits are useful for rebuilding a real policy.
 // Source misses are sampled unless full capture was explicitly requested.
 if(full || (reason!=1 && counts[reason]<=128) ||
    (reason==1 && counts[reason]<=16))
    fprintf(stderr,"GOW60_KEY key=%s reason=%u mode=%u\n",key,reason,match.mode);
 if((calls%128)==0)
    fprintf(stderr,"GOW60_POLICY total=%u hit=%u source=%u stage=%u lowered=%u\n",
            calls,counts[0],counts[1],counts[2],counts[3]);
 if(match.mode)apply(s,match.mode);
 return match.mode;
}
}
