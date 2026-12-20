// SPDX-License-Identifier: MIT
// Offline IR3 A/B test. No device, shader files or renderer required.
// Optional local SPIR-V input uses a synthetic single-set resource layout.
// Trusted local SPIR-V only. No cache is read or sent by CI.
// --mrt5 fs... preserves all color exports and runs only sel=0.
// [--depth] fs... or [--depth] --pairs vs fs [vs fs ...].
// For an ER8 reference, link this harness with the baseline ir3_nir.c,
// leave the cutout scheduler off (sel=0) and compare to the new sel=1.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "ir3/ir3_compiler.h"
#include "ir3/ir3_nir.h"
#include "spirv/nir_spirv.h"
#include "er6_nir.h"
#include "er11_sat.h"
#include "er11_address.h"
#include "er13_shader.h"
#define REQUIRE(x) do { if (!(x)) { fprintf(stderr,"failed: %s at %d\n",#x,__LINE__); abort(); } } while (0)


// Host-only fixture for set zero, single SSBOs and uncombined textures/samplers.
struct test_layout {unsigned buffers; unsigned base;};
static bool resources(nir_builder *b, nir_instr *ins, void *data)
{
   auto l=*static_cast<test_layout*>(data);
   b->cursor=nir_before_instr(ins);
   if(ins->type==nir_instr_type_tex) {
      auto *t=nir_instr_as_tex(ins);
      for(unsigned j=0;j<t->num_srcs;++j) {
         auto &src=t->src[j];
         bool samp=src.src_type==nir_tex_src_sampler_deref;
         if(!samp && src.src_type!=nir_tex_src_texture_deref) continue;
         auto *d=nir_src_as_deref(src.src);
         REQUIRE(d && d->deref_type==nir_deref_type_var && d->var->data.descriptor_set==0);
         auto *v=d->var;
         unsigned slot=l.buffers+v->data.binding;
         auto *handle=nir_bindless_resource_ir3(b,32,nir_imm_int(b,slot),.desc_set=0,.access=ACCESS_CAN_SPECULATE);
         nir_src_rewrite(&src.src,handle);
         src.src_type=samp?nir_tex_src_sampler_handle:nir_tex_src_texture_handle;
      }
      return true;
   }
   if(ins->type!=nir_instr_type_intrinsic)return false;
   auto *i=nir_instr_as_intrinsic(ins);
   switch(i->intrinsic) {
   case nir_intrinsic_vulkan_resource_index: {
      REQUIRE(nir_intrinsic_desc_set(i)==0 && nir_src_is_const(i->src[0]) && nir_src_as_uint(i->src[0])==0);
      auto *v=nir_vec3(b,nir_imm_int(b,0),nir_imm_int(b,2*nir_intrinsic_binding(i)),nir_imm_int(b,1));
      nir_def_replace(&i->def,v);
      return true;
   }
   case nir_intrinsic_load_vulkan_descriptor: {
      auto *v=nir_vec3(b,nir_channel(b,i->src[0].ssa,0),nir_channel(b,i->src[0].ssa,1),nir_imm_int(b,0));
      nir_def_replace(&i->def,v);
      return true;
   }
   case nir_intrinsic_store_ssbo:
   case nir_intrinsic_ssbo_atomic:
   case nir_intrinsic_ssbo_atomic_swap: {
      unsigned k = i->intrinsic==nir_intrinsic_store_ssbo ? 1 : 0;
      auto *h=nir_bindless_resource_ir3(b,32,nir_channel(b,i->src[k].ssa,1),.desc_set=0,.access=ACCESS_CAN_SPECULATE);
      nir_src_rewrite(&i->src[k],h);
      return true;
   }
   case nir_intrinsic_load_ssbo: {
      auto *h=nir_bindless_resource_ir3(b,32,nir_channel(b,i->src[0].ssa,1),.desc_set=0,.access=ACCESS_CAN_SPECULATE);
      nir_src_rewrite(&i->src[0],h);
      REQUIRE(nir_intrinsic_access(i)&ACCESS_NON_WRITEABLE);
      nir_intrinsic_set_access(i,gl_access_qualifier(nir_intrinsic_access(i)|ACCESS_CAN_SPECULATE));
      return true;
   }
   case nir_intrinsic_load_push_constant: {
      auto *x=nir_load_const_ir3(b,i->num_components,i->def.bit_size,nir_ushr_imm(b,i->src[0].ssa,2),.base=l.base+nir_intrinsic_base(i));
      nir_def_replace(&i->def,x);
      return true;
   }
   default:return false;
   }
}

static nir_shader *read_stage(struct ir3_compiler *c, const char *path, mesa_shader_stage stage)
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
   auto *s = spirv_to_nir(words.data(),words.size(),nullptr,stage,
                          "main",&opts,ir3_get_compiler_options(c));
   REQUIRE(s);
   nir_lower_variable_initializers(s,nir_var_function_temp);
   nir_lower_returns(s);
   nir_inline_functions(s);
   nir_opt_deref(s);
   nir_remove_non_entrypoints(s);
   nir_lower_variable_initializers(s,nir_var_all);
   nir_lower_global_vars_to_local(s);
   nir_opt_copy_prop_vars(s);
   nir_opt_dce(s);
   nir_shader_gather_info(s,nir_shader_get_entrypoint(s));
   nir_lower_var_copies(s);
   nir_opt_copy_prop_vars(s);
   nir_opt_combine_stores(s,nir_var_all);
   nir_lower_system_values(s);
   if(stage==MESA_SHADER_FRAGMENT)er6_center_fs(s);
   nir_lower_is_helper_invocation(s);
   struct ir3_optimize_options opt = {};
   ir3_optimize_loop(c,&opt,s);
   return s;
}

static unsigned prelink(nir_shader *fs,bool depth,bool mrt5)
{
   nir_opt_peephole_select_options po = {};
   po.discard_ok=true;
   nir_opt_peephole_select(fs,&po);
   unsigned buffers=0;
   nir_foreach_variable_with_modes(var,fs,nir_var_mem_ssbo) buffers=std::max(buffers,unsigned(var->data.binding+1));

   fs->info.num_ssbos=fs->info.num_ubos=0;
   const nir_opt_access_options access_options={true};
   nir_opt_access(fs,&access_options);
   ir3_nir_lower_io_vars_to_temporaries(fs);
   nir_lower_explicit_io(fs,nir_var_mem_push_const,nir_address_format_32bit_offset);
   nir_lower_explicit_io(fs,nir_var_mem_ubo|nir_var_mem_ssbo,nir_address_format_vec2_index_32bit_offset);
   nir_assign_io_var_locations(fs,nir_var_shader_in);
   nir_assign_io_var_locations(fs,nir_var_shader_out);
   nir_lower_mem_access_bit_sizes_options sizes = {};
   sizes.callback=ir3_mem_access_size_align;
   sizes.modes=nir_var_mem_push_const|nir_var_mem_ubo;
   nir_lower_mem_access_bit_sizes(fs,&sizes);
   ir3_nir_lower_io(fs);
   if(fs->info.stage==MESA_SHADER_FRAGMENT) {
      if (!mrt5) er6_prune_fs(fs,depth?255:24);
      nir_opt_move_discards_to_top(fs);
   }
   return buffers;
}

static void link_opts(nir_shader *s,void *data)
{
   struct ir3_optimize_options opt={};
   ir3_optimize_loop(static_cast<ir3_compiler *>(data),&opt,s);
}

static void compile_stage(ir3_compiler *c,nir_shader *fs,unsigned sel,bool depth,unsigned n,unsigned buffers)
{
   test_layout l={buffers,unsigned(c->shared_consts_base_offset*4)};
   nir_recompute_io_bases(fs,nir_var_shader_out);
   nir_opt_constant_folding(fs);
   nir_shader_instructions_pass(fs,resources,nir_metadata_control_flow,&l);
   nir_opt_dce(fs);
   nir_remove_dead_variables(fs,nir_var_mem_ssbo|nir_var_mem_ubo|nir_var_uniform|nir_var_mem_push_const,nullptr);
   nir_shader_gather_info(fs,nir_shader_get_entrypoint(fs));
   struct ir3_shader_options opt={};

   ir3_finalize_nir(c,&opt.nir_options,fs);
   if (sel && fs->info.stage==MESA_SHADER_VERTEX) er11_vertex_select(fs);
   if (sel && fs->info.stage==MESA_SHADER_FRAGMENT && depth) {
      er11_shadow(fs);
      opt.shadow_samples = er11_shadow_samples(fs);
   }
   if (sel && fs->info.stage==MESA_SHADER_FRAGMENT && !depth) {
      er11_select_cutout(fs);
      unsigned samples = 0;
      er11_split_tail(fs, &samples);
      opt.cutout_samples = samples;
   }
   nir_validate_shader(fs,"offline");
   auto *shader=ir3_shader_from_nir(c,fs,&opt);
   struct ir3_shader_key key={};
   auto *v=ir3_shader_create_variant(shader,&key,false);
   REQUIRE(v);
   auto &i=v->info;
   printf("sel=%u lanes=%u IR3=%u regs=%u waves=%u spill=%u nop=%u pre=%u ss=%u sy=%u ss_wait=%u sy_wait=%u kill=%u outputs=%u buffers=%u\n",
      sel,n,i.instrs_count,i.max_reg+1,i.max_waves,i.stp_count+i.ldp_count,i.nops_count,i.preamble_instrs_count,i.ss,i.sy,i.sstall,i.systall,v->has_kill,v->outputs_count,buffers);
   ralloc_free(v);
   ir3_shader_destroy(shader);
}


static void pair(ir3_compiler *c,const char *vp,const char *fp,bool depth,bool mrt5)
{
   auto *vs=vp?read_stage(c,vp,MESA_SHADER_VERTEX):nullptr;
   auto *fs=read_stage(c,fp,MESA_SHADER_FRAGMENT);
   for (unsigned k=0;k<(mrt5?1u:2u);++k) {
      auto *v=vs?nir_shader_clone(nullptr,vs):nullptr;
      auto *f=nir_shader_clone(nullptr,fs);
      unsigned n=k&&!depth?er11_opt_cutout(f):0;
      if(k&&depth)er11_shadow(f);
      unsigned vb=v?prelink(v,depth,mrt5):0;
      unsigned fb=prelink(f,depth,mrt5);
      if (v) {
         nir_shader *both[]={v,f};
         nir_opt_varyings_bulk(both,2,true,UINT32_MAX,UINT32_MAX,link_opts,c,nullptr);
         compile_stage(c,v,k,depth,0,vb);
      }
      compile_stage(c,f,k,depth,n,fb);
   }
   if (vs) ralloc_free(vs);
   ralloc_free(fs);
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


static void gow47_fixture(struct ir3_compiler *c, const char *model, unsigned mode)
{
   auto b = nir_builder_init_simple_shader(MESA_SHADER_FRAGMENT,
                                           ir3_get_compiler_options(c),"export test");
   auto *s = b.shader;
   auto *pos = nir_load_frag_coord(&b);
   nir_demote_if(&b,nir_flt(&b,nir_channel(&b,pos,1),nir_imm_float(&b,2.0f)));
   for (unsigned k=0; k<5; ++k) {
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
      REQUIRE(v && v->has_kill && v->outputs_count==5);
      instr[i]=v->info.instrs_count;
      waves[i]=v->info.max_waves;
      spill[i]=v->info.stp_count+v->info.ldp_count;
      regs[i]=v->info.max_reg+1;
      ralloc_free(v);
      ir3_shader_destroy(shader);
   }
   printf("GOW47 MRT5 %s mode=%u lanes=%u IR3=%u->%u regs=%u->%u waves=%u->%u spill=%u->%u\n",
          model,mode,n,instr[0],instr[1],regs[0],regs[1],waves[0],waves[1],spill[0],spill[1]);
   REQUIRE(instr[1]<instr[0] && waves[1]>=waves[0] && spill[1]<=spill[0]);
}


static void check_address(struct ir3_compiler *c)
{
   // Positive cases cover both colour and depth. Negative cases must
   // abandon the entire plan, including a valid coordinate prefix.
   enum Mode { Color, Shadow, Disabled, Mixed, NoKill, Fetch, Write,
               Deep, Long, Indirect, SampleSource, MemorySource, NoLoad, Count };
   for (unsigned m = 0; m < Count; ++m) {
      auto b = nir_builder_init_simple_shader(MESA_SHADER_FRAGMENT,
                                              ir3_get_compiler_options(c), "address");
      auto *s = b.shader;
      auto *xy = nir_trim_vector(&b, nir_load_frag_coord(&b), 2);
      auto *x = nir_channel(&b, xy, 0);
      auto *zero = nir_imm_int(&b, 0);
      auto *index = nir_f2u32(&b, x);
      nir_tex_builder args = {};
      args.coord = xy;
      args.dim = GLSL_SAMPLER_DIM_2D;
      args.dest_type = nir_type_float32;
      nir_build_tex(&b, nir_texop_tex, args);
      auto *cond = nir_flt(&b, x, nir_imm_float(&b, 12.0f));
      auto *branch = nir_push_if(&b, cond);
      auto *child = nir_if_first_then_block(branch);
      auto *parent = nir_def_instr(cond)->block;
      auto *uv = nir_vec2(&b, nir_iand(&b, x, nir_imm_int(&b, -2)), x);
      args.coord = uv;
      auto *tex = nir_build_tex(&b, nir_texop_tex, args);
      auto *offset = nir_load_const_ir3(&b, 1, 32, m == Indirect ? index : zero);
      if (m == SampleSource)
         offset = nir_channel(&b, tex, 0);
      if (m == MemorySource)
         offset = nir_load_ssbo_ir3(&b, 1, 32, zero, index, index);
      for (unsigned n = 0; n < (m == Deep ? 13u : 1u); ++n)
         offset = nir_iadd(&b, offset, index);
      if (m == Long)
         for (unsigned n = 0; n < 40; ++n)
            nir_iadd(&b, offset, index);
      auto *addr = nir_ushr_imm(&b, offset, 2);
      auto *read = m == NoLoad ? nullptr : nir_load_ssbo_ir3(&b, 1, 32, zero, addr, addr);
      nir_pop_if(&b, nullptr);
      s->info.fs.uses_discard = m != NoKill;
      s->info.fs.uses_fbfetch_output = m == Fetch;
      s->info.writes_memory = m == Write;
      unsigned color = m == Color || m == Mixed ? 4 : 0;
      unsigned shadow = m == Color || m == Disabled ? 0 : 2;
      bool expected = m == Color || m == Shadow;
      REQUIRE(er11_address_schedule(s, color, shadow) == expected);
      REQUIRE(nir_def_instr(uv)->block == (expected ? parent : child));
      REQUIRE(nir_def_instr(addr)->block == (expected ? parent : child));
      REQUIRE(nir_def_instr(tex)->block == child);
      REQUIRE(!read || nir_def_instr(read)->block == child);
      REQUIRE(!er11_address_schedule(s, color, shadow));
      nir_validate_shader(s, "after address schedule");
      ralloc_free(s);
   }
}

static void check_budget(struct ir3_compiler *c)
{
   for (unsigned samples=0;samples<=6;++samples) {
      for (unsigned repeated=0;repeated<2;++repeated) {
         auto b=nir_builder_init_simple_shader(MESA_SHADER_FRAGMENT,
                                               ir3_get_compiler_options(c),"budget");
         auto *s=b.shader;
         auto *coord=nir_trim_vector(&b,nir_load_frag_coord(&b),2);
         auto *type=glsl_texture_type(GLSL_SAMPLER_DIM_2D,false,GLSL_TYPE_FLOAT);
         auto *first=nir_variable_create(s,nir_var_uniform,type,"first");
         for (unsigned k=0;k<samples;++k) {
            auto *var=(k==0 || repeated)?first:nir_variable_create(s,nir_var_uniform,type,"other");
            nir_tex_builder args={};
            args.coord=coord;
            args.texture_deref=nir_build_deref_var(&b,var);
            args.dim=GLSL_SAMPLER_DIM_2D;
            args.dest_type=nir_type_float32;
            nir_build_tex_struct(&b,nir_texop_tex,args);
         }
         bool repeat=false;
         REQUIRE(!er11_cutout_budget(s,false,repeat));
         REQUIRE(er11_opaque_budget(s)==(samples>0 && samples<=3));
         s->info.fs.uses_discard=true;
         REQUIRE(!er11_opaque_budget(s));
         REQUIRE(er11_cutout_budget(s,false,repeat)==
                 (samples>0 && samples<=5 && (samples<=3 || repeated)));
         REQUIRE(!er11_shadow_samples(s));
         s->info.io_lowered=true;
         REQUIRE(er11_shadow_samples(s)==(samples<=3 ? samples : 0));
         s->info.outputs_written=BITFIELD64_BIT(FRAG_RESULT_DEPTH);
         REQUIRE(!er11_shadow_samples(s));
         s->info.outputs_written=0;
         s->info.writes_memory=true;
         REQUIRE(!er11_shadow_samples(s));
         s->info.io_lowered=false;
         REQUIRE(!er11_cutout_budget(s,false,repeat));
         s->info.writes_memory=false;
         for (unsigned i=0;i<257;++i)
            coord=nir_fadd_imm(&b,coord,0.25f);
         REQUIRE(!er11_cutout_budget(s,false,repeat));
         ralloc_free(s);
      }
   }
}

static void check_tail(struct ir3_compiler *c)
{
   for (unsigned samples=2;samples<=5;++samples) {
      for (unsigned mode=0;mode<9;++mode) {
         auto b=nir_builder_init_simple_shader(MESA_SHADER_FRAGMENT,
                                               ir3_get_compiler_options(c),"tail");
         auto *s=b.shader;
         auto *xy=nir_trim_vector(&b,nir_load_frag_coord(&b),2);
         auto *x=nir_channel(&b,xy,0);
         for (unsigned k=0;k<samples;++k) {
            nir_tex_builder args={};
            args.coord=xy;
            args.dim=GLSL_SAMPLER_DIM_2D;
            args.dest_type=nir_type_float32;
            nir_build_tex(&b,nir_texop_tex,args);
         }
         if (mode==1) nir_fneu(&b,x,x);
         auto *cond=nir_flt(&b,x,nir_imm_float(&b,15.0f));
         nir_push_if(&b,cond);
         auto *keep=nir_flt(&b,x,nir_imm_float(&b,10.0f));
         nir_push_if(&b,mode==2?cond:keep);
         nir_pop_if(&b,nullptr);
         nir_push_else(&b,nullptr);
         auto *reject=nir_imm_bool(&b,mode==3);
         nir_pop_if(&b,nullptr);
         auto *val=nir_if_phi(&b,keep,reject);
         if (mode==4) nir_load_helper_invocation(&b,1);
         nir_demote_if(&b,nir_inot(&b,val));
         if (mode==5) nir_demote(&b);
         s->info.fs.uses_discard=true;
         s->info.io_lowered=mode!=6;
         s->info.writes_memory=mode==7;
         s->info.fs.uses_fbfetch_output=mode==8;
         unsigned ready=100;
         const bool expected=mode==0 && samples>=3 && samples<=4;
         REQUIRE(er11_split_tail(s,&ready)==expected);
         const unsigned hint=mode==0 && samples==2 ? 2 : 0;
         REQUIRE(ready==(expected?samples:hint));
         unsigned reject_count=0, conditional_count=0;
         nir_foreach_block(block,nir_shader_get_entrypoint(s)) {
            nir_foreach_instr(ins,block) {
               if (ins->type!=nir_instr_type_intrinsic) continue;
               auto op=nir_instr_as_intrinsic(ins)->intrinsic;
               reject_count+=op==nir_intrinsic_demote;
               conditional_count+=op==nir_intrinsic_demote_if;
            }
         }
         REQUIRE(reject_count==unsigned(expected || mode==5) && conditional_count==1);
         REQUIRE(!er11_split_tail(s,&ready) && ready==hint);
         ralloc_free(s);
      }
   }
}

// Exercise the exact matcher, including cases where replacing the else
// operand with true would change which shadow texels survive.
static void check_shadow_bool(ir3_compiler *c)
{
   for (int mode = 0; mode < 10; ++mode) {
      auto b = nir_builder_init_simple_shader(MESA_SHADER_FRAGMENT,
                                              ir3_get_compiler_options(c),"shadow predicate");
      auto *s = b.shader;
      auto *pos = nir_load_frag_coord(&b);
      auto *x = nir_channel(&b, pos, 0);
      auto *y = nir_channel(&b, pos, 1);
      auto *zero = nir_imm_int(&b, 0);
      auto *one = nir_imm_int(&b, 1);
      auto *test = nir_ine(&b, x, mode == 1 ? one : zero);
      auto *alpha = nir_ine(&b, y, zero);
      auto *both = mode == 2 ? nir_ior(&b, test, alpha) :
                   mode == 9 ? nir_iand(&b, alpha, test) : nir_iand(&b, test, alpha);
      auto *fallback = nir_icsel_eqz(&b, mode == 3 ? nir_channel(&b, pos, 2) : x, y, mode == 4 ? zero : one);
      auto *branch = nir_push_if(&b, mode == 5 ? both : nir_inot(&b, both));
      auto *keep = nir_b2i32(&b, alpha);
      nir_push_else(&b, branch);
      nir_pop_if(&b, branch);
      auto *value = nir_if_phi(&b, keep, fallback);
      auto *discard = nir_ieq(&b, mode == 6 ? one : zero, value);
      nir_demote_if(&b, discard);
      s->info.fs.uses_discard = true;
      s->info.writes_memory = mode == 7;
      s->info.outputs_written = mode == 8 ? 1 : 0;
      nir_validate_shader(s, "before shadow predicate");
      REQUIRE(er13_shadow(s) == (mode == 0 || mode == 9));
      REQUIRE(!er13_shadow(s));
      nir_validate_shader(s, "after shadow predicate");
      ralloc_free(s);
   }
}

static void check_er14(ir3_compiler *c)
{
   for (unsigned mode = 0; mode < 8; ++mode) {
      auto b = nir_builder_init_simple_shader(MESA_SHADER_FRAGMENT,
                                              ir3_get_compiler_options(c),"shadow polarity");
      auto *s = b.shader;
      auto *pos = nir_load_frag_coord(&b);
      auto *test = nir_ine_imm(&b, nir_channel(&b, pos, 0), 0);
      auto *value = nir_ine_imm(&b, nir_channel(&b, pos, 1), 0);
      auto *branch = nir_push_if(&b, test);
      auto *a = mode == 2 ? value : nir_inot(&b, value);
      nir_push_else(&b, branch);
      auto *other = mode == 3 ? test : nir_imm_bool(&b, mode == 1);
      nir_pop_if(&b, branch);
      auto *v = nir_if_phi(&b, a, other);
      auto *cond = mode == 4 ? v : nir_inot(&b, v);
      if (mode == 5) nir_demote_if(&b, v);
      if (mode == 6) nir_demote_if(&b, cond);
      nir_demote_if(&b, cond);
      s->info.fs.uses_discard = true;
      s->info.outputs_written = mode == 7 ? 1 : 0;
      nir_validate_shader(s, "before shadow polarity");
      REQUIRE(er14_shadow_polarity(s) == (mode < 2));
      REQUIRE(!er14_shadow_polarity(s));
      nir_validate_shader(s, "after shadow polarity");
      ralloc_free(s);
   }

   for (unsigned mode = 0; mode < 8; ++mode) {
      auto b = nir_builder_init_simple_shader(MESA_SHADER_FRAGMENT,
                                              ir3_get_compiler_options(c),"mask balance");
      auto *s = b.shader;
      auto *pos = nir_load_frag_coord(&b);
      auto *x = nir_channel(&b,pos,0);
      auto *y = nir_channel(&b,pos,1);
      auto *z = nir_channel(&b,pos,2);
      if (mode != 1) {
         auto *t = nir_tex_instr_create(s,1);
         t->op = nir_texop_tex;
         t->sampler_dim = GLSL_SAMPLER_DIM_2D;
         t->dest_type = nir_type_float32;
         t->coord_components = 2;
         t->src[0].src_type = nir_tex_src_coord;
         t->src[0].src = nir_src_for_ssa(nir_trim_vector(&b,pos,2));
         nir_def_init(&t->instr,&t->def,4,32);
         nir_builder_instr_insert(&b,&t->instr);
      }
      auto *root = mode == 2 ? x : nir_fsqrt(&b,x);
      auto *first = nir_push_if(&b,nir_flt(&b,root,y));
      auto *p = nir_flt(&b,x,z);
      auto *q = nir_flt(&b,y,z);
      auto *u = nir_flt(&b,x,y);
      auto *a = mode == 3 ? q : nir_iand(&b,p,q);
      auto *last = mode == 4 ? u : nir_inot(&b,u);
      auto *pair = nir_ior(&b,p,last);
      if (mode == 5) nir_demote_if(&b,pair);
      auto *condition = nir_ior(&b,a,pair);
      auto *inner = nir_push_if(&b,nir_inot(&b,condition));
      nir_pop_if(&b,inner);
      nir_demote_if(&b,condition);
      nir_pop_if(&b,first);
      s->info.fs.uses_discard = mode != 6;
      s->info.writes_memory = mode == 7;
      nir_validate_shader(s,"before mask balance");
      REQUIRE(er14_balance_mask(s) == (mode == 0));
      REQUIRE(!er14_balance_mask(s));
      nir_validate_shader(s,"after mask balance");
      ralloc_free(s);
   }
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
      opts.push_ubo_with_preamble=true;
      opts.bindless_fb_read_descriptor=-1;
      opts.bindless_fb_read_slot=-1;
      opts.storage_16bit=true;
      opts.storage_8bit=true;
      opts.shared_push_consts=true;
      opts.lower_draw_id=true;
      const auto *info=fd_dev_info_raw(&id);
      REQUIRE(info);
      auto *c=ir3_compiler_create(nullptr,&id,info,&opts);
      if (argc==1 && gen) for (unsigned mode : {0u,1u,2u,3u,4u,6u,7u,8u,9u}) gow47_fixture(c,"A840",mode);
      if (argc==1) { check_budget(c); check_tail(c); check_address(c); check_shadow_bool(c); check_er14(c); }
      if (argc==1)
         for (unsigned k=0;k<10;k++) synthetic(c,gen?"A840":"A830",k);
      else if (gen) {
         // Select the pipeline format independently of shader outputs.
         // A shadow pass may still declare unused color exports.
         const bool depth = !strcmp(argv[1],"--depth");
         REQUIRE(!depth || argc>2);
         const bool mrt5 = !strcmp(argv[1],"--mrt5");
         int first=(depth || mrt5)?2:1;
         REQUIRE(first<argc);
         const bool pairs=!strcmp(argv[first],"--pairs");
         first+=pairs;
         REQUIRE(first<argc && (!pairs || (argc-first)%2==0));
         for (int j=first;j<argc;j+=pairs?2:1)
            pair(c,pairs?argv[j]:nullptr,argv[j+pairs],depth,mrt5);
      }
      ir3_compiler_destroy(c);
   }
   glsl_type_singleton_decref();
}
