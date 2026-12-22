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
