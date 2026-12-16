// SPDX-License-Identifier: MIT
// Driver-independent IR3 compilation experiment. No clocks or game assets.
#include <cstdio>
#include <cstdlib>
#include "ir3/ir3_compiler.h"
#include "ir3/ir3_nir.h"
#include "er6_nir.h"
#include "er7_ir3.h"

static void run(struct ir3_compiler *c, const char *model, const char *name,
                unsigned colors, unsigned drop, bool sample, unsigned mode)
{
   nir_builder b = nir_builder_init_simple_shader(MESA_SHADER_FRAGMENT,
                           ir3_get_compiler_options(c), "ER7 offline IR3");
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
   auto *lo = nir_flt(&b,alpha,nir_imm_float(&b,0.4f));
   auto *hi = nir_flt(&b,nir_imm_float(&b,0.98f),alpha);
   nir_demote_if(&b, lo);
   if (mode == 1)
      hi = nir_ior(&b, lo, hi);
   if (mode == 6)
      hi = nir_iand(&b,lo,hi);
   if (mode == 2)
      hi = nir_ior(&b,hi,nir_load_helper_invocation(&b, 1));
   if (mode == 3) {
      auto *cond = nir_push_if(&b, hi);
      nir_demote(&b);
      nir_pop_if(&b,cond);
   } else {
      nir_demote_if(&b,hi);
   }
   if (mode == 4 || mode == 5) {
      for (unsigned j=0;j<3;j++) {
         auto *v = nir_f2f32(&b, nir_f2f16(&b, color[j]));
         auto *w = mode==4 ? nir_imm_float(&b,1.0f) : nir_channel(&b,color[j],3);
         color[j]=nir_vec4(&b,nir_channel(&b,v,0),nir_channel(&b,v,1),
                          nir_channel(&b,v,2),w);
      }
   }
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
   if (mode==2 && er7_merge(s)) abort();
   if (mode==4 || mode==5) {
      auto *t = nir_shader_clone(nullptr,s);
      bool ok = nir_shader_intrinsics_pass(t,er7_exact_output,nir_metadata_control_flow,nullptr);
      if (ok != (mode==4)) abort();
      ralloc_free(t);
   }
   nir_lower_system_values(s);
   er6_center_fs(s);
   bool pruned = er6_prune_fs(s,drop);
   nir_opt_move_discards_to_top(s);
   nir_recompute_io_bases(s, nir_var_shader_out);
   nir_shader_gather_info(s,nir_shader_get_entrypoint(s));
   struct ir3_shader_options options={};
   ir3_finalize_nir(c,&options.nir_options,s);
   if (!er7_eligible(s)) {
      fprintf(stderr,"unexpected eligibility failure %s\n",name);
      abort();
   }
   auto *clone = nir_shader_clone(nullptr,s);
   auto *shader=ir3_shader_from_nir(c,s,&options);
   struct ir3_shader_key key = {};
   const auto *v=ir3_shader_create_variant(shader,&key,false);
   if(!v || !v->has_kill || v->sample_shading) abort();
   auto before=v->info;
   const unsigned outputs = v->outputs_count;
   printf("CASE %s %s pruned=%u outputs=%u ",model,name,unsigned(pruned),outputs);
   v = er7_choose(v,clone,c,options,&key,false,drop,true);
   if(!v || !v->has_kill || v->sample_shading || v->outputs_count!=outputs ||
      v->info.max_waves < before.max_waves || v->info.stp_count > before.stp_count ||
      v->info.ldp_count > before.ldp_count || v->info.instrs_count > before.instrs_count ||
      (drop==255 && outputs) || (drop==24 && outputs!=3))
      abort();
   ralloc_free(const_cast<struct ir3_shader_variant *>(v));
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
      run(c,model,"depth_no_export",0,255,true,0);
      run(c,model,"depth_dead_export",1,255,true,0);
      run(c,model,"depth_accumulated_exec",0,255,true,1);
      run(c,model,"depth_subset_exec",1,255,true,6);
      run(c,model,"depth_helper_guard",0,255,true,2);
      run(c,model,"depth_branch",1,255,false,3);
      run(c,model,"gbuffer3",3,0,false,0);
      run(c,model,"gbuffer5_two_unused",5,24,false,0);
      run(c,model,"gbuffer5_sample",5,24,true,0);
      run(c,model,"gbuffer5_accumulated_exec",5,24,true,1);
      run(c,model,"gbuffer5_half_one",5,24,true,4);
      run(c,model,"gbuffer5_mixed_full",5,24,true,5);
      ir3_compiler_destroy(c);
   }
   glsl_type_singleton_decref();
}
