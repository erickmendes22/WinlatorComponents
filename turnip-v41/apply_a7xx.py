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

print("A7xx R1 uniform shuffle preserved; command-stream trim removed.")
