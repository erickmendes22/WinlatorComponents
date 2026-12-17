// SPDX-License-Identifier: MIT
// Offline IR3 A/B test. No device, shader files or renderer required.
// Optional local SPIR-V input only measures the front-end pattern.
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "ir3/ir3_compiler.h"
#include "ir3/ir3_nir.h"
#include "spirv/nir_spirv.h"
#include "er6_nir.h"
#include "er11_sat.h"
#define REQUIRE(x) do { if (!(x)) { fprintf(stderr,"failed: %s at %d\n",#x,__LINE__); abort(); } } while (0)

static unsigned count_alu(nir_shader *s)
{
   unsigned n = 0;
   nir_foreach_block(block, nir_shader_get_entrypoint(s)) {
      nir_foreach_instr(i, block) {
         if (i->type == nir_instr_type_alu) ++n;
      }
   }
   return n;
}

static void probe(struct ir3_compiler *c, const char *path)
{
   FILE *f = fopen(path, "rb");
   REQUIRE(f && fseek(f,0,SEEK_END)==0);
   long bytes = ftell(f);
   REQUIRE(bytes>=20 && bytes<=16*1024*1024 && bytes%4==0);
   std::vector<uint32_t> words(bytes/4);
   rewind(f);
   REQUIRE(fread(words.data(),4,words.size(),f)==words.size());
   fclose(f);
   spirv_to_nir_options opts = {};
   opts.environment = NIR_SPIRV_VULKAN;
   opts.mediump_16bit_alu = true;
   opts.ubo_addr_format = opts.ssbo_addr_format = nir_address_format_vec2_index_32bit_offset;
   opts.phys_ssbo_addr_format = opts.global_addr_format = nir_address_format_64bit_global;
   opts.push_const_addr_format = nir_address_format_logical;
   opts.shared_addr_format = nir_address_format_32bit_offset;
   opts.min_ubo_alignment = 64;
   opts.min_ssbo_alignment = 4;
   auto *s = spirv_to_nir(words.data(),words.size(),nullptr,MESA_SHADER_FRAGMENT,
                          "main",&opts,ir3_get_compiler_options(c));
   REQUIRE(s);
   nir_lower_global_vars_to_local(s);
   nir_opt_copy_prop_vars(s);
   nir_opt_dce(s);
   nir_shader_gather_info(s,nir_shader_get_entrypoint(s));
   nir_lower_var_copies(s);
   nir_opt_copy_prop_vars(s);
   nir_opt_combine_stores(s,nir_var_all);
   nir_lower_system_values(s);
   er6_center_fs(s);
   nir_lower_is_helper_invocation(s);
   struct ir3_optimize_options opt = {};
   ir3_optimize_loop(c,&opt,s);
   unsigned before = count_alu(s);
   unsigned matched = er11_saturate_exports(s);
   nir_validate_shader(s,"SPIR-V export probe");
   printf("local NIR only: lanes=%u ALU=%u->%u\n",matched,before,count_alu(s));
   if (getenv("ER11_DUMP_NIR")) nir_print_shader(s,stderr);
   ralloc_free(s);
}

static void synthetic(struct ir3_compiler *c, const char *model, unsigned mode)
{
   auto b = nir_builder_init_simple_shader(MESA_SHADER_FRAGMENT,
                                           ir3_get_compiler_options(c),"export test");
   auto *s = b.shader;
   auto *pos = nir_load_frag_coord(&b);
   nir_demote_if(&b,nir_flt(&b,nir_channel(&b,pos,1),nir_imm_float(&b,2.0f)));
   for (unsigned k=0; k<3; ++k) {
      auto *var = nir_variable_create(s,nir_var_shader_out,glsl_vec4_type(),"output");
      var->data.location = FRAG_RESULT_DATA0+k+(mode==5?3:0);
      nir_def *values[4];
      for (unsigned j=0; j<4; ++j) {
         auto *x = nir_fadd_imm(&b,nir_channel(&b,pos,j),float(5*k+j+1));
         auto *zero = nir_imm_float(&b,mode==3?1.0f:0.0f);
         auto *y = mode==2?nir_channel(&b,pos,0):x;
         b.fp_math_ctrl = nir_fp_no_fast_math;
         values[j] = mode==1?nir_bcsel(&b,nir_feq(&b,x,y),x,zero):
                     nir_bcsel(&b,nir_fneu(&b,x,y),zero,mode==4?nir_channel(&b,pos,j):x);
      }
      if (mode==8 || mode==9) {
         // Real read-modify-write form used for separate SPIR-V channels.
         // Mode 8 keeps one live output read. Mode 9 overwrites every lane.
         auto *old = nir_load_var(&b,var);
         for (unsigned lane=(mode==8?1:0);lane<4;++lane) {
            nir_def *comps[4];
            for (unsigned a=0;a<4;++a)
               comps[a] = a==lane ? values[a] : nir_channel(&b,old,a);
            old = nir_vec(&b,comps,4);
         }
         nir_store_var(&b,var,old,15);
      } else {
         nir_store_var(&b,var,nir_vec(&b,values,4),15);
      }
   }
   nir_shader_gather_info(s,nir_shader_get_entrypoint(s));
   s->info.fs.uses_fbfetch_output = mode==6;
   s->info.fs.color_is_dual_source = mode==7;
   if (mode>=8) {
      REQUIRE(s->info.outputs_read);
      struct ir3_optimize_options opt = {};
      ir3_optimize_loop(c,&opt,s);
   }
   auto *after = nir_shader_clone(nullptr,s);
   unsigned n = er11_saturate_exports(after);
   REQUIRE(n==((mode<2 || mode==9)?12u:0u));
   REQUIRE(!er11_saturate_exports(after));
   if (mode>=2 && mode!=9) { ralloc_free(s); ralloc_free(after); return; }
   unsigned instr[2], waves[2], spill[2], regs[2];
   for (unsigned i=0; i<2; ++i) {
      auto *fs = i?after:s;
      nir_validate_shader(fs,"ER11 export");
      nir_lower_system_values(fs);
      er6_center_fs(fs);
      ir3_nir_lower_io_vars_to_temporaries(fs);
      nir_assign_io_var_locations(fs,nir_var_shader_out);
      ir3_nir_lower_io(fs);
      nir_recompute_io_bases(fs,nir_var_shader_out);
      nir_shader_gather_info(fs,nir_shader_get_entrypoint(fs));
      struct ir3_shader_options opt = {};
      ir3_finalize_nir(c,&opt.nir_options,fs);
      auto *shader=ir3_shader_from_nir(c,fs,&opt);
      struct ir3_shader_key key = {};
      auto *v=ir3_shader_create_variant(shader,&key,false);
      REQUIRE(v && v->has_kill && v->outputs_count==3);
      instr[i]=v->info.instrs_count;
      waves[i]=v->info.max_waves;
      spill[i]=v->info.stp_count+v->info.ldp_count;
      regs[i]=v->info.max_reg+1;
      ralloc_free(v);
      ir3_shader_destroy(shader);
   }
   printf("%s mode=%u lanes=%u IR3=%u->%u regs=%u->%u waves=%u->%u spill=%u->%u\n",
          model,mode,n,instr[0],instr[1],regs[0],regs[1],waves[0],waves[1],spill[0],spill[1]);
   REQUIRE(instr[1]<instr[0] && waves[1]>=waves[0] && spill[1]<=spill[0]);
}

int main(int argc, char **argv)
{
   setbuf(stdout,nullptr);
   glsl_type_singleton_init_or_ref();
   for (unsigned gen=0;gen<2;gen++) {
      struct fd_dev_id id={};
      id.chip_id=gen?0xffff44050A31ull:0x44050001ull;
      struct ir3_compiler_options opts={};
      opts.disable_cache=true;
      const auto *info=fd_dev_info_raw(&id);
      REQUIRE(info);
      auto *c=ir3_compiler_create(nullptr,&id,info,&opts);
      if (argc==1)
         for (unsigned k=0;k<10;k++) synthetic(c,gen?"A840":"A830",k);
      else if (gen)
         for (int j=1;j<argc;j++) probe(c,argv[j]);
      ir3_compiler_destroy(c);
   }
   glsl_type_singleton_decref();
}
