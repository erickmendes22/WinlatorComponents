// SPDX-License-Identifier: MIT
#pragma once
#include "nir/nir_builder.h"

// The fixed function write clamps these channels anyway. NIR fsat maps
// NaN to zero. Keep the original value for every other use of the select.
static inline nir_scalar
er11_sanitized_value(nir_scalar s)
{
   const nir_scalar none = {};
   if (!nir_scalar_is_alu(s) || nir_scalar_alu_op(s) != nir_op_bcsel)
      return none;
   nir_scalar p = nir_scalar_chase_alu_src(s, 0);
   if (!nir_scalar_is_alu(p))
      return none;
   const nir_op op = nir_scalar_alu_op(p);
   if (op != nir_op_fneu && op != nir_op_feq)
      return none;
   nir_scalar x = nir_scalar_chase_alu_src(s, op == nir_op_feq ? 1 : 2);
   nir_scalar z = nir_scalar_chase_alu_src(s, op == nir_op_feq ? 2 : 1);
   if (x.def->bit_size != 32 || nir_scalar_is_const(x) || !nir_scalar_is_zero(z) ||
       !nir_scalar_equal(x, nir_scalar_chase_alu_src(p, 0)) ||
       !nir_scalar_equal(x, nir_scalar_chase_alu_src(p, 1)))
      return none;
   return x;
}

static inline bool
er11_saturate_store(nir_builder *b, nir_intrinsic_instr *i, void *data)
{
   if (i->intrinsic != nir_intrinsic_store_deref)
      return false;
   auto *d = nir_src_as_deref(i->src[0]);
   if (!nir_deref_mode_is(d, nir_var_shader_out) || d->deref_type != nir_deref_type_var)
      return false;
   const auto *v = d->var;
   if (v->data.location < FRAG_RESULT_DATA0 || v->data.location > FRAG_RESULT_DATA2 ||
       v->data.index || v->data.location_frac || v->type != glsl_vec4_type())
      return false;
   nir_def *value = i->src[1].ssa;
   if (value->bit_size != 32 || value->num_components != 4)
      return false;

   nir_scalar lanes[4];
   bool changed = false;
   b->cursor = nir_before_instr(&i->instr);
   const auto flags = b->fp_math_ctrl;
   b->fp_math_ctrl = nir_fp_no_fast_math;
   for (unsigned j = 0; j < 4; ++j) {
      lanes[j] = nir_scalar_resolved(value, j);
      if (!(nir_intrinsic_write_mask(i) & (1u << j)))
         continue;
      nir_scalar x = er11_sanitized_value(lanes[j]);
      if (!x.def)
         continue;
      auto *sat = nir_fsat(b, nir_channel(b, x.def, x.comp));
      lanes[j] = nir_get_scalar(sat, 0);
      ++*static_cast<unsigned *>(data);
      changed = true;
   }
   b->fp_math_ctrl = flags;
   if (changed)
      nir_src_rewrite(&i->src[1], nir_vec_scalars(b, lanes, 4));
   return changed;
}

static inline unsigned
er11_saturate_exports(nir_shader *s)
{
   if (s->info.stage != MESA_SHADER_FRAGMENT || s->info.io_lowered ||
       s->info.fs.color_is_dual_source || s->info.fs.uses_fbfetch_output)
      return 0;
   // SPIR-V component writes start as vec4 read/modify/write. After
   // scalarization, the recorded outputs_read mask may be stale. Reject
   // every actual surviving output read, alias or indirect dereference.
   nir_foreach_function_impl(impl, s) {
      nir_foreach_block(block, impl) {
         nir_foreach_instr(ins, block) {
            if (ins->type != nir_instr_type_deref)
               continue;
            auto *d = nir_instr_as_deref(ins);
            if (!nir_deref_mode_is(d, nir_var_shader_out))
               continue;
            nir_foreach_use(use, &d->def) {
               auto *parent = nir_src_use_instr(use);
               if (parent->type != nir_instr_type_intrinsic ||
                   nir_instr_as_intrinsic(parent)->intrinsic != nir_intrinsic_store_deref ||
                   use != &nir_instr_as_intrinsic(parent)->src[0])
                  return 0;
            }
         }
      }
   }
   unsigned n = 0;
   if (nir_shader_intrinsics_pass(s, er11_saturate_store, nir_metadata_control_flow, &n))
      NIR_PASS(_, s, nir_opt_dce);
   return n;
}
