// SPDX-License-Identifier: MIT
// Included only by the local host test after er6_nir.h.
static inline void checked_center_fs(nir_shader *s)
{
   er6_center_fs(s);
   if (s->info.fs.uses_sample_qualifier || s->info.fs.uses_sample_shading ||
       BITSET_TEST(s->info.system_values_read, SYSTEM_VALUE_SAMPLE_ID) ||
       BITSET_TEST(s->info.system_values_read, SYSTEM_VALUE_SAMPLE_POS))
      abort();
   nir_foreach_shader_in_variable(var, s)
      if (var->data.sample) abort();
   nir_foreach_block(block, nir_shader_get_entrypoint(s)) {
      nir_foreach_instr(ins, block) {
         if (ins->type != nir_instr_type_intrinsic) continue;
         switch (nir_instr_as_intrinsic(ins)->intrinsic) {
         case nir_intrinsic_load_sample_id:
         case nir_intrinsic_load_sample_pos:
         case nir_intrinsic_interp_deref_at_sample:
         case nir_intrinsic_load_barycentric_sample:
         case nir_intrinsic_load_barycentric_at_sample:
            abort();
         default:
            break; // Sample mask and helper coverage remain legal.
         }
      }
   }
}
