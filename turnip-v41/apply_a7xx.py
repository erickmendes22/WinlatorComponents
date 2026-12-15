#!/usr/bin/env python3
"""Generation-7-only overlay for pinned V41 Patched Mesa."""
from pathlib import Path
import sys

root = Path(sys.argv[1]).resolve()
def replace_once(path, old, new):
    p = root / path
    s = p.read_text()
    assert s.count(old) == 1, (path, s.count(old), old)
    p.write_text(s.replace(old, new, 1))

ir = "src/freedreno/ir3/ir3_lower_subgroups.c"
# Broadcast approach: Nikolay Nadorichev / maxjivi05, Droid-Deck/Drivers.
replace_once(ir, """   nir_def *index = intrin->src[1].ssa;

   if (intrin->intrinsic == nir_intrinsic_shuffle) {
      /* The hw only does relative shuffles/rotates""", """   nir_def *index = intrin->src[1].ssa;
   struct ir3_shader *shader = data;
   const bool fast = shader->compiler->gen == 7 &&
                     val->num_components == 1 && val->bit_size == 32 &&
                     index->bit_size == 32;

   /* An absolute uniform source requires a broadcast, not N relative
    * rotations. Retain the original lowering for every other generation
    * and for divergent or non-scalar indices. */
   if (fast && !val->divergent)
      return val;

   if (fast && intrin->intrinsic == nir_intrinsic_shuffle &&
       !index->divergent) {
      nir_def *res = nir_read_invocation_cond_ir3(
         b, 32, val, nir_ieq(b, nir_load_subgroup_invocation(b), index));
      res->divergent = false;
      return res;
   }

   if (intrin->intrinsic == nir_intrinsic_shuffle) {
      /* The hw only does relative shuffles/rotates""")
replace_once(ir, """   return nir_shader_lower_instructions(nir, filter_shuffle, lower_shuffle,
                                        NULL);""", """   return nir_shader_lower_instructions(nir, filter_shuffle, lower_shuffle,
                                        shader);""")

# Conservative adaptation of the Droid-Deck/Drivers tu CS reset fix by xlulx.
h = "src/freedreno/vulkan/tu_cs.h"
c = "src/freedreno/vulkan/tu_cs.cc"
replace_once(h, "   uint32_t next_bo_size;\n", """   uint32_t next_bo_size;
   uint32_t a7xx_initial_size;
   uint8_t a7xx_small_resets;
""")
replace_once(c, "   cs->next_bo_size = initial_size;\n", """   cs->next_bo_size = initial_size;
   cs->a7xx_initial_size = initial_size;
""")
replace_once(c, """tu_cs_reset(struct tu_cs *cs)
{
   cs->status = VK_SUCCESS;""", """tu_cs_reset(struct tu_cs *cs)
{
   const bool valid_recording = cs->status == VK_SUCCESS;
   cs->status = VK_SUCCESS;""")
replace_once(c, """   for (uint32_t i = 0; i + 1 < cs->read_only.bo_count; ++i) {
      TU_RMV(resource_destroy, cs->device, cs->read_only.bos[i]);
      tu_bo_finish(cs->device, cs->read_only.bos[i]);
   }

   for (uint32_t i = 0; i + 1 < cs->read_write.bo_count; ++i) {""", """   /* Shrink only a simple, completed grow stream. Consecutive small
    * recordings avoid reallocating on every alternating large/small frame.
    * A7xx alone gets this policy; all other paths retain their old behavior. */
   if (valid_recording && cs->mode == TU_CS_MODE_GROW &&
       cs->read_only.bo_count == 1 && !cs->read_write.bo_count &&
       !cs->refcount_bo && !cs->writeable && !cs->cond_stack_depth &&
       cs->device->physical_device->info->chip == A7XX) {
      struct tu_bo *bo = cs->read_only.bos[0];
      const uint32_t capacity = tu_sanitize_ib_size(bo->size / sizeof(uint32_t));
      uint32_t *map = static_cast<uint32_t *>(bo->map);
      if (map && cs->start && cs->cur && cs->end == map + capacity &&
          cs->start >= map && cs->start <= cs->cur && cs->cur <= cs->end &&
          capacity >= 16384 && capacity > cs->a7xx_initial_size &&
          (uint32_t)(cs->cur - map) < capacity / 4) {
         if (++cs->a7xx_small_resets >= 3) {
            const uint32_t used = cs->cur - map;
            TU_RMV(resource_destroy, cs->device, bo);
            tu_bo_finish(cs->device, bo);
            cs->read_only.bo_count = 0;
            cs->start = cs->cur = cs->reserved_end = cs->end = NULL;
            cs->next_bo_size = tu_sanitize_ib_size(
               MAX2(cs->a7xx_initial_size, MAX2(used, 1u) * 2u));
            cs->a7xx_small_resets = 0;
         }
      } else {
         cs->a7xx_small_resets = 0;
      }
   } else {
      cs->a7xx_small_resets = 0;
   }

   for (uint32_t i = 0; i + 1 < cs->read_only.bo_count; ++i) {
      TU_RMV(resource_destroy, cs->device, cs->read_only.bos[i]);
      tu_bo_finish(cs->device, cs->read_only.bos[i]);
   }

   for (uint32_t i = 0; i + 1 < cs->read_write.bo_count; ++i) {""")
print("A7xx overlay applied: scalar uniform broadcast and conservative CS trim.")
