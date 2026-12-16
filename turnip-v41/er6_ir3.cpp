// SPDX-License-Identifier: MIT
// Driver-independent IR3 compilation experiment. No clocks or game assets.
#include <cstdio>
#include <cstdlib>
#include "ir3/ir3_compiler.h"
#include "ir3/ir3_nir.h"
#include "er6_nir.h"

static void run(struct ir3_compiler *c, const char *model, const char *name,
                unsigned colors, unsigned drop, bool sample, bool er6)
{
   nir_builder b = nir_builder_init_simple_shader(MESA_SHADER_FRAGMENT,
                           ir3_get_compiler_options(c), "ER6 offline IR3");
   auto s = b.shader;
   s->info.io_lowered = true;
   s->info.fs.uses_sample_shading = sample;
   s->info.num_textures = 4;
   nir_def *uv = nir_fmul_imm(&b, nir_trim_vector(&b,nir_load_frag_coord(&b),2), 0.001f);
   if (sample)
      uv = nir_fadd(&b, uv, nir_fmul_imm(&b, nir_load_sample_pos(&b),0.01f));
   nir_def *tex[4];
   for (unsigned j=0;j<4;j++) {
      nir_tex_builder args = {};
      args.coord = uv;
      args.texture_index = j;
      args.sampler_index = j;
      args.dim = GLSL_SAMPLER_DIM_2D;
      args.dest_type = nir_type_float32;
      tex[j] = nir_build_tex_struct(&b, nir_texop_tex, args);
   }
   // Three independently live targets share inputs. Optional targets
   // consume extra ALU, including part of the fourth sampler.
   nir_def *color[5];
   for (unsigned j=0; j<5; ++j) {
      auto v=tex[j%4];
      for (unsigned k=0;k<5;++k)
         v=nir_fsat(&b,nir_fadd(&b,nir_fmul_imm(&b,v,0.67f+0.01f*j),
                                 nir_fmul_imm(&b,tex[(j+k)%4],0.13f+0.02f*k)));
      color[j]=v;
   }
   nir_def *alpha = nir_channel(&b, tex[0],3);
   nir_demote_if(&b,nir_flt(&b,alpha,nir_imm_float(&b,0.4f)));
   nir_demote_if(&b,nir_flt(&b,nir_imm_float(&b,0.98f),alpha));
   for(unsigned i=0;i<colors;i++) {
      auto *out=nir_store_output(&b,color[i],nir_imm_int(&b,0));
      nir_io_semantics sem = {};
      sem.location=FRAG_RESULT_DATA0+i;
      sem.num_slots=1;
      nir_intrinsic_set_base(out,i);
      nir_intrinsic_set_write_mask(out,15);
      nir_intrinsic_set_src_type(out,nir_type_float32);
      nir_intrinsic_set_io_semantics(out,sem);
   }
   s->num_outputs=colors;
   nir_shader_gather_info(s,nir_shader_get_entrypoint(s));
   nir_validate_shader(s,"synthetic FS");
   if(er6) er6_center_fs(s);
   else nir_opt_dce(s);
   bool pruned = er6 && er6_prune_fs(s,drop);
   bool moved = er6 && nir_opt_move_discards_to_top(s);
   nir_recompute_io_bases(s, nir_var_shader_out);
   nir_shader_gather_info(s,nir_shader_get_entrypoint(s));
   struct ir3_shader_options options={};
   ir3_finalize_nir(c,&options.nir_options,s);
   auto *shader=ir3_shader_from_nir(c,s,&options);
   struct ir3_shader_key key = {};
   auto *v=ir3_shader_create_variant(shader,&key,false);
   if(!v || !v->has_kill || (er6 && v->sample_shading)) abort();
   const auto &x=v->info;
   printf("ER6-IR3 %s %s %s inst=%u cat5=%u regs=%d waves=%d stp=%u ldp=%u sample=%d pruned=%d moved=%d\n",
          model,name,er6?"ER6":"ER5",x.instrs_count,x.instrs_per_cat[5],x.max_reg+1,
          int(x.max_waves),x.stp_count,x.ldp_count,int(v->sample_shading),int(pruned),int(moved));
   ralloc_free(v);
   ir3_shader_destroy(shader);
}
int main()
{
   setbuf(stdout,nullptr);
   glsl_type_singleton_init_or_ref();
   for (unsigned gen=0;gen<2;gen++) {
      struct fd_dev_id id={};
      id.chip_id=gen?0xffff44050A31ull:0x44050001ull;
      const char *model=gen?"A840":"A830";
      struct ir3_compiler_options opts={};
      opts.disable_cache=true;
      const auto *info=fd_dev_info_raw(&id);
      if(!info) abort();
      auto *c=ir3_compiler_create(nullptr,&id,info,&opts);
      for (unsigned pass=0;pass<=1;++pass) {
         run(c,model,"depth_no_export",0,255,true,pass);
         run(c,model,"depth_dead_export",1,255,true,pass);
         run(c,model,"gbuffer3",3,0,false,pass);
         run(c,model,"gbuffer5_two_unused",5,24,false,pass);
         run(c,model,"gbuffer5_all_live",5,0,false,pass);
         run(c,model,"gbuffer3_sample",3,0,true,pass);
      }
      ir3_compiler_destroy(c);
   }
   glsl_type_singleton_decref();
}
