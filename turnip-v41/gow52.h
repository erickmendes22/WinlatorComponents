// SPDX-License-Identifier: MIT
#pragma once
#include <stdint.h>
// Scheduling hints only. Keys count NIR operations, never program bytes.
struct gow52_policy {
   unsigned tex, lod, loads, eq, select_count, shuffle, mul;
   unsigned outstanding_sy, outstanding_ss, latency, issue;
   unsigned inputs, expensive, penalty, critical;
   const char *moves;
};
static const struct gow52_policy gow52_profiles[] = {
   {0,0,0,0,0,0,0,8,8,0,0,0,0,3,0,""},
   {2,0,1,7,19,6,86,2,8,12,1,6,66,256,128,"xb"},
   {3,0,2,7,26,6,93,8,8,80,4,128,32,512,64,"xs"},
   {4,0,1,7,19,6,91,3,8,0,2,32,65,1024,16,"xb"},
   {4,0,2,7,23,6,98,4,8,80,2,64,112,512,64,"t"},
   {4,0,2,7,26,6,101,8,8,0,0,64,65,512,16,""},
   {4,0,2,7,27,6,102,8,8,0,0,128,66,512,64,""},
   {5,0,1,7,19,6,107,6,8,0,0,9,80,128,64,"d"},
   {5,0,1,7,23,6,96,4,8,12,4,32,128,128,8,"x"},
   {5,0,2,7,23,6,95,3,8,0,2,16,112,256,4,"s"},
   {5,0,2,7,26,6,97,8,8,0,0,12,65,256,16,""},
   {5,0,2,7,26,6,98,3,8,0,2,12,112,64,64,"x"},
   {6,0,1,7,28,6,123,3,8,0,2,6,96,1024,1,"d"},
   {6,0,1,7,28,6,124,4,8,80,2,9,96,128,24,""},
   {6,0,2,7,27,6,122,8,8,0,0,6,66,64,4,""},
   {6,0,2,7,29,6,104,4,8,80,2,64,70,512,64,"sl"},
   {6,0,2,7,32,6,116,3,2,16,133955840,1,3,0,0,"d"},
   {8,0,4,8,40,12,225,2,2,64,100729089,12,80,512,64,"d"},
   {11,0,29,21,123,12,358,4,8,12,2,1,0,0,0,""},
   {11,1,39,22,119,12,328,16,12,4,2,1,0,0,0,"xb"},
   {12,0,7,8,47,18,246,8,8,0,0,9,64,64,128,""},
   {13,0,1,7,19,6,161,6,2,16,67117575,1,0,0,0,"xb"},
   {14,0,2,8,35,12,244,8,8,0,0,1,0,0,0,"xs"},
   {14,0,29,21,120,12,361,8,4,4,2,1,1,0,0,"lb"},
   {14,1,39,22,109,12,377,2,8,80,4,1,2,0,0,""},
   {15,0,2,7,27,6,259,8,8,0,0,1,0,0,0,""},
   {15,6,9,8,44,12,330,2,8,12,1,12,112,64,2,""},
   {16,0,2,9,47,18,237,3,4,16,67175367,1,3,0,0,"s"},
   {17,1,39,22,112,12,411,6,8,80,2,1,1,0,0,""},
   {18,0,1,7,19,6,222,8,1,16,0,1,3,0,0,"d"},
   {18,0,2,8,39,12,205,8,8,80,4,1,2,0,96,""},
   {21,1,43,22,120,12,533,8,8,0,0,1,1,0,0,"xb"},
   {22,1,39,22,109,12,447,1,8,80,2,0,0,3,0,""},
   {22,1,40,18,125,12,423,4,8,12,4,4,66,256,64,"d"},
   {23,1,39,22,114,12,462,4,8,12,1,1,2,0,0,""},
   {26,7,43,17,138,18,566,6,8,4,2,1,0,0,0,"ls"},
   {27,1,49,18,121,12,580,1,4,4,2,1,0,0,8,"sl"},
   {30,1,52,31,154,12,602,6,8,4,133759109,2,1,0,0,"s"},
};
static inline const struct gow52_policy *gow52_policy_for(unsigned id) {
   return &gow52_profiles[id < sizeof(gow52_profiles)/sizeof(gow52_profiles[0]) ? id : 0];
}
#ifdef GOW52_NIR
static unsigned gow52_select(nir_shader *s) {
   if(s->info.stage!=MESA_SHADER_FRAGMENT || s->info.fs.uses_fbfetch_output ||
      s->info.fs.color_is_dual_source || s->info.fs.uses_discard)return 0;
   unsigned colors=0,tex=0,lod=0,loads=0,eq=0,sel=0,shuffle=0,mul=0;
   nir_foreach_block(b,nir_shader_get_entrypoint(s)) {
      nir_foreach_instr(ins,b) {
         if(ins->type==nir_instr_type_tex){
            auto op=nir_instr_as_tex(ins)->op;
            tex+=op==nir_texop_tex;
            lod+=op==nir_texop_txl;
         } else if(ins->type==nir_instr_type_alu) {
            auto op=nir_instr_as_alu(ins)->op;
            eq+=op==nir_op_ieq;
            sel+=op==nir_op_bcsel;
            mul+=op==nir_op_fmul;
         } else if(ins->type==nir_instr_type_intrinsic) {
            auto *i=nir_instr_as_intrinsic(ins);
            loads+=i->intrinsic==nir_intrinsic_load_ssbo;
            shuffle+=i->intrinsic==nir_intrinsic_shuffle_xor;
            if(i->intrinsic==nir_intrinsic_store_output){
               unsigned loc=nir_intrinsic_io_semantics(i).location;
               if(loc<FRAG_RESULT_DATA0 || loc>FRAG_RESULT_DATA4 ||
                  !nir_src_is_const(i->src[1]) || nir_src_as_uint(i->src[1]) ||
                  nir_intrinsic_write_mask(i)!=(loc==FRAG_RESULT_DATA4?3u:15u))return 0;
               colors|=1u<<(loc-FRAG_RESULT_DATA0);
            }
         }
      }
   }
   if(colors!=31)return 0;
   for(unsigned id=1;id<sizeof(gow52_profiles)/sizeof(gow52_profiles[0]);id++){
      const auto &p=gow52_profiles[id];
      if(tex!=p.tex || lod!=p.lod || loads!=p.loads || eq!=p.eq ||
         sel!=p.select_count || shuffle!=p.shuffle || mul!=p.mul)continue;
      for(const char *step=p.moves; *step; ++step){
         switch(*step){
         case 'l': nir_opt_group_loads(s,nir_group_all,32);break;
         case 's': nir_opt_sink(s,nir_move_options(nir_move_alu|nir_move_comparisons|nir_move_load_ssbo));break;
         case 't': nir_opt_sink(s,nir_move_options(nir_move_tex_sample|nir_move_tex_load));break;
         case 'm': nir_opt_move(s,nir_move_options(nir_move_alu|nir_move_comparisons|nir_move_load_ssbo));break;
         case 'b': nir_opt_move(s,nir_move_comparisons);break;
         case 'x': nir_opt_move(s,nir_move_options(nir_move_tex_sample|nir_move_tex_load));break;
         case 'd': nir_opt_sink(s,nir_move_load_ssbo);break;
         }
      }
      static thread_local unsigned printed;
      if(++printed<=64)fprintf(stderr,"GOW52 MRT5 schedule=%u tex=%u loads=%u\n",id,tex,loads);
      return id;
   }
   return 0;
}
#endif
