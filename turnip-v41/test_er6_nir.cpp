// SPDX-License-Identifier: MIT
#include <cstdio>
#include <cstdlib>
#include "er6_nir.h"
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"failure at %d: %s\n",__LINE__,#x); abort(); } } while (0)

static unsigned count_op(nir_shader *s, nir_intrinsic_op op)
{
   unsigned n = 0;
   nir_foreach_block(block, nir_shader_get_entrypoint(s)) {
      nir_foreach_instr(instr, block) {
         if (instr->type == nir_instr_type_intrinsic &&
             nir_instr_as_intrinsic(instr)->intrinsic == op)
            ++n;
      }
   }
   return n;
}

static void test(unsigned drop, bool dual, bool fb)
{
   static const nir_shader_compiler_options opts = {};
   nir_builder b = nir_builder_init_simple_shader(MESA_SHADER_FRAGMENT, &opts, "ER6 test");
   auto s = b.shader;
   s->info.io_lowered = true;
   s->info.fs.uses_sample_shading = true;
   s->info.fs.uses_sample_qualifier = true;
   nir_def *x = nir_channel(&b, nir_load_frag_coord(&b), 0);
   nir_def *used[5];
   for (unsigned i = 0; i < 5; ++i) {
      used[i] = nir_fmul_imm(&b, x, float(2+i));
      for (unsigned k = 1; k <= 8; ++k)
         used[i] = nir_fadd_imm(&b, used[i], float(k));
   }
   nir_demote_if(&b, nir_flt(&b, nir_channel(&b, nir_load_frag_coord(&b), 1), nir_imm_float(&b, 3.0f)));
   nir_def *id = nir_load_sample_id(&b);
   nir_def *pos = nir_channel(&b,nir_load_sample_pos(&b), 0);
   nir_def *depth = nir_fadd(&b, nir_i2f32(&b, id), pos);
   auto store = [&](nir_def *v, unsigned index, unsigned slot, nir_alu_type type) {
      auto *out = nir_store_output(&b, v, nir_imm_int(&b,0));
      nir_io_semantics sem = {};
      sem.location = slot;
      sem.num_slots = 1;
      nir_intrinsic_set_base(out, index);
      nir_intrinsic_set_write_mask(out, 1);
      nir_intrinsic_set_src_type(out, type);
      nir_intrinsic_set_io_semantics(out, sem);
   };
   for (unsigned i=0; i<5; i++)
      store(used[i], i, FRAG_RESULT_DATA0 + i, nir_type_float32);
   store(depth, 5, FRAG_RESULT_DEPTH, nir_type_float32);
   store(nir_load_sample_mask_in(&b), 6, FRAG_RESULT_SAMPLE_MASK, nir_type_uint32);
   s->num_outputs = 7;
   nir_shader_gather_info(s, nir_shader_get_entrypoint(s));
   nir_validate_shader(s, "test input");
   CHECK(count_op(s,nir_intrinsic_store_output) == 7);
   er6_center_fs(s);
   CHECK(!s->info.fs.uses_sample_shading && !s->info.fs.uses_sample_qualifier);
   CHECK(!count_op(s,nir_intrinsic_load_sample_id) && !count_op(s,nir_intrinsic_load_sample_pos));
   CHECK(count_op(s,nir_intrinsic_load_sample_mask_in) == 1);
   s->info.fs.color_is_dual_source = dual;
   s->info.fs.uses_fbfetch_output = fb;
   const unsigned removed = dual || fb ? 0 : __builtin_popcount(drop & 31);
   CHECK(er6_prune_fs(s,drop) == (removed != 0));
   CHECK(!er6_prune_fs(s,drop));
   CHECK(count_op(s,nir_intrinsic_store_output) == 7 - removed);
   CHECK(count_op(s,nir_intrinsic_demote_if) == 1);
   CHECK(count_op(s,nir_intrinsic_load_sample_mask_in) == 1);
   if (!dual && !fb) {
      bool moved = nir_opt_move_discards_to_top(s);
      nir_validate_shader(s, "ER6 specialization");
      if (drop == 24) CHECK(moved);
      unsigned live = 0;
      nir_foreach_block(block, nir_shader_get_entrypoint(s)) {
         nir_foreach_instr(ins, block) {
            if (ins->type != nir_instr_type_intrinsic) continue;
            auto *intr = nir_instr_as_intrinsic(ins);
            if (intr->intrinsic != nir_intrinsic_store_output) continue;
            const unsigned loc = nir_intrinsic_io_semantics(intr).location;
            live |= 1u << loc;
            if (loc == FRAG_RESULT_DEPTH)
               CHECK(nir_src_is_const(intr->src[0]) && nir_src_as_float(intr->src[0]) == 0.5f);
         }
      }
      CHECK(live == (((31u & ~drop) << FRAG_RESULT_DATA0) | (1u << FRAG_RESULT_DEPTH) | (1u << FRAG_RESULT_SAMPLE_MASK)));
   }
   ralloc_free(s);
}

int main()
{
   glsl_type_singleton_init_or_ref();
   for (unsigned i=0; i<256; ++i) {
      test(i,false,false);
      test(i,true,false);
      test(i,false,true);
   }
   glsl_type_singleton_decref();
   puts("ER6 NIR: 768 synthetic masks/guards passed. 1x depth=0.5, coverage, demote, MRT selection and idempotence checked.");
}
