// SPDX-License-Identifier: MIT
#pragma once
// R62: remove arithmetic work from FS/CS, rather than reschedule R61.
namespace gow62 {
static nir_shader *prepare(nir_shader *s, unsigned mode=0) {
   if (mode>1) return nullptr;
   if (s->info.stage != MESA_SHADER_FRAGMENT && s->info.stage != MESA_SHADER_COMPUTE)
      return nullptr;
   if (s->info.stage == MESA_SHADER_FRAGMENT &&
       (s->info.fs.uses_fbfetch_output || s->info.fs.pixel_interlock_ordered ||
        s->info.fs.pixel_interlock_unordered || s->info.fs.sample_interlock_ordered ||
        s->info.fs.sample_interlock_unordered)) return nullptr;
   auto *n=nir_shader_clone(ralloc_parent(s),s);
   // Upstream NIR algebraic passes preserve integer and float-control semantics.
   // Reassociate for scalar integer preamble; don't enable scalar float reassociation.
   auto flags=(nir_reassociate_options)(nir_reassociate_cse_heuristic|nir_reassociate_scalar_int_math);
   bool changed=false;
   if (mode==0) {
      changed=nir_opt_reassociate(n,flags);
      changed|=nir_opt_reassociate_bfi(n);
      changed|=nir_opt_reassociate_loop(n,flags);
   } else if (mode==1) {
      nir_opt_peephole_select_options select={};
      select.limit=64;
      // Do not speculate memory or expensive operations. Pure cheap ALU
      // branches may be flattened to avoid divergent flow.
      changed=nir_opt_peephole_select(n,&select);
   }

   if (!changed) {ralloc_free(n);return nullptr;}
   nir_opt_constant_folding(n);
   nir_opt_copy_prop(n);
   nir_opt_cse(n);
   nir_opt_dce(n);
   nir_validate_shader(n,"GOW62 arithmetic work reduction");
   return n;
}
static const ir3_shader_variant *choose(const ir3_shader_variant *base,nir_shader *n,
    ir3_compiler *c,const ir3_shader_options *opts,const ir3_shader_key *key,
    bool executable,bool &accepted) {
   accepted=false;
   if (!n || !base) {if(n)ralloc_free(n);return base;}
   auto *shader=ir3_shader_from_nir(c,n,opts);
   auto *alt=ir3_shader_create_variant(shader,key,executable);
   accepted=gow60::prefer(base,alt) && alt->info.instrs_count<base->info.instrs_count;
   ir3_shader_destroy(shader);
   if(accepted){ralloc_free(const_cast<ir3_shader_variant*>(base));return alt;}
   if(alt)ralloc_free(alt);
   return base;
}
}
