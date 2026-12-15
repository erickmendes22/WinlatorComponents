#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
from pathlib import Path
import sys

root = Path(sys.argv[1]).resolve()
def replace_once(path, old, new):
    p = root / path
    s = p.read_text()
    assert s.count(old) == 1, (path, s.count(old), old[:200])
    p.write_text(s.replace(old, new, 1))

compiler = 'src/freedreno/ir3/ir3_compiler.c'
nir = 'src/freedreno/ir3/ir3_nir.c'
preamble = 'src/freedreno/ir3/ir3_nir_opt_preamble.c'
drirc = 'src/freedreno/vulkan/00-turnip-defaults.conf'
replace_once(compiler, '#include "ir3_compiler.h"\n', '#include "ir3_compiler.h"\n#include "ir3_a7xx_policy.h"\n')
replace_once(compiler, '   compiler->nir_options = ir3_base_options;\n', '''   compiler->nir_options = ir3_base_options;
   if (compiler->gen == 7) {
      /* Count every live component conservatively as a full register. The
       * budget targets four resident wave pairs at double threadsize. This
       * only controls optional GCM hoists; the normal RA remains authoritative.
       * Do not copy the Gen8 register file or change any HW limit. */
      compiler->nir_options.max_gcm_loop_pressure =
         ir3_a7xx_gcm_pressure(compiler->gen, compiler->reg_size_vec4);
   }
''')
replace_once(nir, '#include "util/u_debug.h"\n', '#include <stdio.h>\n#include "util/u_debug.h"\n#include "util/u_atomic.h"\n#include "ir3_a7xx_policy.h"\n')
replace_once(nir, '   /* do idiv lowering after first opt loop to get a chance to propagate\n', '''   /* Use Mesa's existing pressure-aware GCM (weak GVN), while the shader
    * is still in SSA, before memory vectorization and variant-specific
    * subgroup/preamble lowering. Do not override explicit GCM settings.
    * Keep internal/blit and all other generations on the original path. */
   if (ir3_a7xx_use_gcm(compiler->gen, s->info.internal,
                       is_compute_or_frag(s->info.stage),
                       debug_get_num_option("GCM", -1))) {
      static uint32_t tested, changed;
      const bool moved = OPT(s, nir_opt_gcm, false);
      if (moved) {
         ir3_optimize_loop(compiler, &optimize_options, s);
         p_atomic_inc(&changed);
      }
      const uint32_t total = p_atomic_inc_return(&tested);
      /* Bounded diagnostic: report only at powers of two. This is a count
       * of changed NIR shaders, not GPU time or instructions retired. */
      if ((total & (total - 1)) == 0)
         fprintf(stderr, "Turnip A7xx R4 GCM: tested=%u changed=%u budget=%u\\n",
                 total, p_atomic_read(&changed),
                 compiler->nir_options.max_gcm_loop_pressure);
   }

   /* do idiv lowering after first opt loop to get a chance to propagate
''')
replace_once(preamble, '#include "ir3_compiler.h"\n', '#include "ir3_compiler.h"\n#include "ir3_a7xx_policy.h"\n')
replace_once(preamble, '''   nir_foreach_block (block, main) {
      nir_foreach_instr (instr, block) {
         nir_def *descs[2] = { NULL, NULL };
         nir_def *preamble_descs[2] = { NULL, NULL };
         get_descriptors(instr, descs);''', '''   /* The hardware budget is limited, especially on A7xx Gen1. Prefer
    * descriptors used outside nested control flow, then fill remaining
    * slots using the original traversal. Do not increase the hardware
    * budget or change any descriptor safety/rematerialization check. */
   const unsigned passes = ir3_a7xx_prefetch_passes(v->compiler->gen);
   for (unsigned priority = 0; priority < passes; priority++) {
   nir_foreach_block (block, main) {
      const bool top_level = block->cf_node.parent->type == nir_cf_node_function;
      if (!ir3_a7xx_prefetch_visit(passes, priority, top_level))
         continue;
      nir_foreach_instr (instr, block) {
         nir_def *descs[2] = { NULL, NULL };
         nir_def *preamble_descs[2] = { NULL, NULL };
         get_descriptors(instr, descs);''')
replace_once(preamble, '''         if (state.sampler.num_prefetches == state.max_prefetches &&
             state.tex.num_prefetches == state.max_prefetches)
            goto finished;
      }
   }

finished:
''', '''         if (state.sampler.num_prefetches == state.max_prefetches &&
             state.tex.num_prefetches == state.max_prefetches)
            goto finished;
      }
   }
   }

finished:
''')
replace_once(drirc, '''        <application name="Half-Life: Alyx" application_name_match="hlvr">
''', '''        <!-- A750 alone advertises has_independent_icache_miss. This option
             is ignored by unsupported GPUs in tu_cmd_buffer.cc. The emulator
             reports this exact Vulkan application name. Keep other app profiles
             unchanged; this is a workload-specific candidate, not a global toggle. -->
        <application name="shadPS4" application_name_match="^shadPS4$">
            <option name="tu_independent_icache_miss" value="true" />
        </application>
        <application name="Half-Life: Alyx" application_name_match="hlvr">
''')
(root / 'src/freedreno/ir3/ir3_a7xx_policy.h').write_text((Path(__file__).resolve().parent / 'ir3_a7xx_policy.h').read_text())
print('R4: pressure-aware GCM, descriptor priority, shadPS4 A750 icache profile; 8 anchors verified.')
