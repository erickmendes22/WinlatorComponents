# SPDX-License-Identifier: MIT
from pathlib import Path
def edit(file, old, new):
    p=Path('src/freedreno')/file
    s=p.read_text()
    assert s.count(old)==1,(file,old,s.count(old))
    p.write_text(s.replace(old,new))

edit('vulkan/tu_shader.h', 'bool er14_five : 1;\n   uint32_t padding : 9;',
     'bool er14_five : 1;\n   bool gow47 : 1;\n   uint32_t padding : 8;')
edit('vulkan/tu_pipeline.cc','         fs.er14_five = fixed_exports &&','''         fs.gow47 = fixed_exports &&
            gow47_mrt(g.cb, g.cal, g.rp, g.ms->alpha_to_coverage_enable,
                      g.ms->alpha_to_one_enable);
         fs.er14_five = fixed_exports &&''')
edit('vulkan/tu_shader.cc','      er14_five_exports(nir);',r'''      er14_five_exports(nir);
   if (stage == MESA_SHADER_FRAGMENT && key->gow47) {
      // Clamp only normalized targets 0..2. Preserve live floating point
      // normal/motion attachments, and leave the original SSA users intact.
      const unsigned lanes = er11_saturate_exports<false,true>(nir);
      static thread_local unsigned count, total;
      total += lanes;
      if ((++count & 31) == 1 || (lanes && count <= 32))
         fprintf(stderr, "GOW47 MRT5 variants=%u optimizedLanes=%u last=%u\n",
                 count, total, lanes);
   }''')
edit('ir3/ir3_shader.h','   uint8_t shadow_samples;', '   uint8_t shadow_samples;\n   bool gow47_tex;')
edit('ir3/ir3_nir.c','   /* The address pass above consumes actual sample counts.',r'''   // Limit to compute kernels with several texture operations and writes.
   // Keep all image accesses, barriers, FP flags and subgroup operations.
   so->shader_options.gow47_tex = false;
   if (s->info.stage == MESA_SHADER_COMPUTE && s->info.writes_memory) {
      unsigned samples = 0;
      nir_foreach_block(block, nir_shader_get_entrypoint(s)) {
         nir_foreach_instr(ins, block) {
            if (ins->type == nir_instr_type_tex)
               samples++;
         }
      }
      if (samples >= 6) {
         so->shader_options.gow47_tex = true;
         OPT(s, nir_opt_sink, nir_move_comparisons);
         OPT(s, nir_opt_move, nir_move_comparisons);
         static __thread unsigned selected;
         if ((++selected & 15) == 1)
            fprintf(stderr, "GOW47 IR3 compute variants=%u tex=%u\n", selected, samples);
      }
   }

   /* The address pass above consumes actual sample counts.''')
edit('ir3/ir3_postsched.c','      delay = MAX3(delay, sy_delay, ss_delay);','''      // Only change the priority of ready texture chains. The DAG,
      // actual latency accounting and the legalizer are unchanged.
      if (ctx->v->shader_options.gow47_tex && sy_delay)
         sy_delay = sy_delay + 6;
      delay = MAX3(delay, sy_delay, ss_delay);''')
