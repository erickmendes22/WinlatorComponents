// SPDX-License-Identifier: MIT
#pragma once
#include <cstdio>
#include "ir3/ir3_compiler.h"
#include "ir3/ir3_nir.h"
#include "nir/nir_builder.h"

static inline bool
er7_eligible(const nir_shader *s)
{
   const uint64_t special = BITFIELD64_BIT(FRAG_RESULT_DEPTH) |
                            BITFIELD64_BIT(FRAG_RESULT_STENCIL) |
                            BITFIELD64_BIT(FRAG_RESULT_SAMPLE_MASK);
   return s->info.stage == MESA_SHADER_FRAGMENT && s->info.fs.uses_discard &&
          !s->info.fs.uses_sample_shading && !s->info.writes_memory &&
          !s->info.fs.color_is_dual_source && !s->info.fs.uses_fbfetch_output &&
          !(s->info.outputs_written & special);
}

// After demote(A), only lanes with !A can still be demoted. Strip A
// from a later A|B or discard a redundant A&B. Preserve the first test.
// A blind union of independent predicates can add stalls and registers.
// Only cross a short run of plain ALU and constants in the very same block.
// In particular never cross helper queries, textures, memory, IO or branches.
static inline bool
er7_merge(nir_shader *s)
{
   auto *impl = nir_shader_get_entrypoint(s);
   nir_builder b = nir_builder_create(impl);
   bool progress = false;
   nir_foreach_block(block, impl) {
      nir_intrinsic_instr *prior = nullptr;
      unsigned distance = 0;
      nir_foreach_instr_safe(ins, block) {
         if (ins->type == nir_instr_type_alu || ins->type == nir_instr_type_load_const) {
            if (++distance > 8)
               prior = nullptr;
            continue;
         }
         auto *cur = ins->type == nir_instr_type_intrinsic ? nir_instr_as_intrinsic(ins) : nullptr;
         if (!cur || cur->intrinsic != nir_intrinsic_demote_if) {
            prior = nullptr;
            continue;
         }
         if (prior) {
            auto *a = prior->src[0].ssa;
            auto *z = cur->src[0].ssa;
            auto *op = nir_def_is_alu(z) ? nir_def_as_alu(z) : nullptr;
            if (a == z) {
               nir_instr_remove(ins);
               progress = true;
               continue;
            }
            if (op && (op->op == nir_op_ior || op->op == nir_op_iand) &&
                (op->src[0].src.ssa == a || op->src[1].src.ssa == a)) {
               if (op->op == nir_op_iand) {
                  nir_instr_remove(ins);
                  progress = true;
                  continue;
               }
               const auto &other = op->src[op->src[0].src.ssa == a ? 1 : 0];
               b.cursor = nir_before_instr(ins);
               nir_src_rewrite(&cur->src[0], nir_channel(&b, other.src.ssa, other.swizzle[0]));
               progress = true;
            }
         }
         prior = cur;
         distance = 0;
      }
   }
   return nir_progress(progress, impl, nir_metadata_control_flow);
}

// Recover half exports obscured by a vec constructor. Accept only 0, 1 and
// channels widened from half. Leave mixed full-precision values untouched.
static inline bool
er7_exact_output(nir_builder *, nir_intrinsic_instr *intr, void *)
{
   if (intr->intrinsic != nir_intrinsic_store_output ||
       nir_intrinsic_src_type(intr) != nir_type_float32)
      return false;
   auto sem = nir_intrinsic_io_semantics(intr);
   if (sem.location < FRAG_RESULT_DATA0 || sem.location > FRAG_RESULT_DATA2 ||
       sem.dual_source_blend_index || sem.medium_precision ||
       !nir_src_is_zero(intr->src[1]))
      return false;
   nir_def *v = intr->src[0].ssa;
   if (v->bit_size != 32 || !nir_def_is_alu(v) ||
       nir_def_as_alu(v)->op == nir_op_f2f32)
      return false;
   bool half = false;
   for (unsigned i = 0; i < v->num_components; i++) {
      nir_scalar ch = nir_scalar_resolved(v, i);
      if (nir_scalar_is_const(ch)) {
         const auto bits = nir_scalar_as_uint(ch);
         if (bits != 0 && bits != 0x3f800000u)
            return false;
      } else if (nir_scalar_is_alu(ch) && nir_def_as_alu(ch.def)->op == nir_op_f2f32 &&
                 nir_def_as_alu(ch.def)->src[0].src.ssa->bit_size == 16) {
         half = true;
      } else {
         return false;
      }
   }
   if (!half)
      return false;
   sem.medium_precision = true;
   nir_intrinsic_set_io_semantics(intr, sem);
   return true;
}

static inline bool
er7_better(const struct ir3_shader_variant *base, const struct ir3_shader_variant *trial)
{
   if (!trial || ir3_exceeds_safe_constlen(trial) || !trial->has_kill ||
       trial->sample_shading || trial->writes_pos || trial->writes_smask ||
       trial->writes_stencilref || trial->no_earlyz != base->no_earlyz ||
       trial->outputs_count != base->outputs_count || trial->branchstack > base->branchstack ||
       ir3_shader_halfregs(trial) > ir3_shader_halfregs(base))
      return false;
   const auto &a = base->info;
   const auto &b = trial->info;
   if (!b.er7_kills || b.er7_kills > a.er7_kills ||
       b.er7_last_kill > a.er7_last_kill || b.er7_first_kill > a.er7_first_kill ||
       b.max_waves < a.max_waves || b.max_reg > a.max_reg ||
       b.double_threadsize != a.double_threadsize || b.subgroup_size != a.subgroup_size ||
       b.stp_count > a.stp_count || b.ldp_count > a.ldp_count ||
       b.instrs_per_cat[5] > a.instrs_per_cat[5] || b.instrs_per_cat[6] > a.instrs_per_cat[6] ||
       b.instrs_count > a.instrs_count || b.preamble_instrs_count > a.preamble_instrs_count ||
       b.size > a.size || b.sstall + b.systall > a.sstall + a.systall ||
       b.last_helper > a.last_helper)
      return false;
   return b.instrs_count < a.instrs_count || b.max_waves > a.max_waves ||
          b.stp_count < a.stp_count || b.ldp_count < a.ldp_count ||
          (b.er7_first_kill + 4 <= a.er7_first_kill &&
           b.er7_last_kill < a.er7_last_kill);
}

// Ownership of both base and clone is transferred here. The winner is the
// only variant retained by Turnip. Don't interfere with constlen fallback.
static inline const struct ir3_shader_variant *
er7_choose(const struct ir3_shader_variant *base, nir_shader *clone,
           struct ir3_compiler *compiler, struct ir3_shader_options opts,
           const struct ir3_shader_key *key, bool keep_ir, unsigned mask, bool verbose)
{
   if (!base || !base->has_kill || base->sample_shading || ir3_exceeds_safe_constlen(base)) {
      ralloc_free(clone);
      return base;
   }

   const nir_opt_peephole_select_options flatten = {8, false, false, true};
   const bool flat = nir_opt_peephole_select(clone, &flatten);
   const bool merged = er7_merge(clone);
   const bool packed = mask != 0xff && nir_shader_intrinsics_pass(
      clone, er7_exact_output, nir_metadata_control_flow, nullptr);
   if (flat || merged) {
      nir_opt_constant_folding(clone);
      nir_opt_cse(clone);
      nir_opt_dce(clone);
   }
   nir_validate_shader(clone, "ER7 cutout trial");
   opts.er7_cutout_schedule = true;
   auto *alt = ir3_shader_from_nir(compiler, clone, &opts);
   auto *v = ir3_shader_create_variant(alt, key, keep_ir);
   ir3_shader_destroy(alt);
   if (!v)
      return base;

   const auto &a = base->info;
   const auto &b = v->info;
   const bool win = er7_better(base, v);
   static thread_local unsigned tried[2], wins[2];
   const unsigned i = mask == 0xff;
   wins[i] += win;
   ++tried[i];
   if (verbose || tried[i] <= 8 || (win && wins[i] <= 8) || !(tried[i] & 63))
      fprintf(stderr, "ER7 mask=%02x used=%u total=%u/%u flat=%u merge=%u pack=%u "
              "inst=%u/%u kill=%u/%u first=%u/%u last=%u/%u regs=%d/%d waves=%d/%d "
              "tex=%u/%u stall=%u/%u stp=%u/%u ldp=%u/%u sample=%u\n",
              mask, unsigned(win), wins[i], tried[i], unsigned(flat), unsigned(merged),
              unsigned(packed), a.instrs_count, b.instrs_count, a.er7_kills, b.er7_kills,
              a.er7_first_kill, b.er7_first_kill, a.er7_last_kill, b.er7_last_kill,
              a.max_reg + 1, b.max_reg + 1, int(a.max_waves), int(b.max_waves),
              a.instrs_per_cat[5], b.instrs_per_cat[5], a.sstall+a.systall, b.sstall+b.systall,
              a.stp_count, b.stp_count, a.ldp_count, b.ldp_count, unsigned(v->sample_shading));
   if (win) {
      ralloc_free(const_cast<struct ir3_shader_variant *>(base));
      return v;
   }
   ralloc_free(v);
   return base;
}
