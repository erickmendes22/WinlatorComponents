// SPDX-License-Identifier: MIT
#pragma once
#include "nir/nir_builder.h"

/* Called after SPIR-V system values are lowered and before FS IO lowering.
 * Keep SampleMaskIn (including helper coverage) and all depth/stencil writes. */
static inline void
er6_center_fs(nir_shader *s)
{
   const nir_lower_single_sampled_options opts = {};
   NIR_PASS(_, s, nir_lower_single_sampled, &opts);
   s->info.fs.uses_sample_qualifier = false;
   s->info.fs.uses_sample_shading = false;
   BITSET_CLEAR(s->info.system_values_read, SYSTEM_VALUE_SAMPLE_ID);
   BITSET_CLEAR(s->info.system_values_read, SYSTEM_VALUE_SAMPLE_POS);
   NIR_PASS(_, s, nir_opt_constant_folding);
   NIR_PASS(_, s, nir_opt_dead_cf);
   NIR_PASS(_, s, nir_opt_dce);
}

static inline bool
er6_remove_store(nir_builder *, nir_intrinsic_instr *intr, void *data)
{
   if (intr->intrinsic != nir_intrinsic_store_output)
      return false;

   const unsigned drop = *static_cast<unsigned *>(data);
   const auto sem = nir_intrinsic_io_semantics(intr);
   if (sem.dual_source_blend_index)
      return false;

   if (sem.location == FRAG_RESULT_COLOR && drop == 0xff) {
      nir_instr_remove(&intr->instr);
      return true;
   }
   if (sem.location < FRAG_RESULT_DATA0 || sem.location > FRAG_RESULT_DATA7 ||
       !nir_src_is_const(intr->src[1]))
      return false;

   const unsigned index = sem.location - FRAG_RESULT_DATA0;
   const unsigned off = nir_src_as_uint(intr->src[1]);
   if (off >= 8 - index || !(drop & (1u << (index + off))))
      return false;

   nir_instr_remove(&intr->instr);
   return true;
}

/* Before linking: eliminating consumers can also prune VS varyings. */
static inline bool
er6_prune_fs(nir_shader *s, unsigned drop)
{
   if (!drop || s->info.fs.color_is_dual_source || s->info.fs.uses_fbfetch_output)
      return false;
   if (!nir_shader_intrinsics_pass(s, er6_remove_store, nir_metadata_control_flow, &drop))
      return false;
   NIR_PASS(_, s, nir_opt_dce);
   NIR_PASS(_, s, nir_opt_dead_cf);
   NIR_PASS(_, s, nir_opt_dce);
   nir_shader_gather_info(s, nir_shader_get_entrypoint(s));
   return true;
}
