/* SPDX-License-Identifier: MIT */
#pragma once

/* Late IR3 scheduling aid for compact cutouts selected by Turnip. Put a
 * bounded amount of pure address math next to an outstanding sample. Never
 * issue a sample or SSBO load on an additional path. Keep each SSA producer
 * intact, including float controls, exactness and source swizzles.
 */
struct er11_address_plan {
   nir_block *child;
   nir_instr *order[16];
   unsigned count, depth;
};

static inline bool
er11_address_source(nir_src *src, void *data)
{
   struct er11_address_plan *p = (struct er11_address_plan *)data;
   nir_instr *i = nir_def_instr(src->ssa);
   /* Non-local operands already dominate the unique incoming edge. */
   if (i->block != p->child)
      return true;
   for (unsigned k = 0; k < p->count; ++k)
      if (p->order[k] == i)
         return true;
   if (p->depth >= 10 || !nir_instr_can_speculate(i))
      return false;

   switch (i->type) {
   case nir_instr_type_load_const:
      break;
   case nir_instr_type_intrinsic: {
      /* Only fixed-offset reads from the IR3 constant file. */
      nir_intrinsic_instr *v = nir_instr_as_intrinsic(i);
      if (v->intrinsic != nir_intrinsic_load_const_ir3 || !nir_src_is_const(v->src[0]))
         return false;
      break;
   }
   case nir_instr_type_alu:
      switch (nir_instr_as_alu(i)->op) {
      case nir_op_vec2:
      case nir_op_fmad:
      case nir_op_fround_even:
      case nir_op_f2u32:
      case nir_op_umul_32x16:
      case nir_op_iand:
      case nir_op_iadd:
      case nir_op_ushr:
         break;
      default:
         return false;
      }
      break;
   default:
      return false;
   }

   ++p->depth;
   bool ok = nir_foreach_src(i, er11_address_source, p);
   --p->depth;
   if (!ok || p->count == ARRAY_SIZE(p->order))
      return false;
   p->order[p->count++] = i;
   return true;
}

static inline bool
er11_address_block(nir_block *parent, unsigned color, bool inner)
{
   nir_if *branch = nir_block_get_following_if(parent);
   if (!branch)
      return false;
   nir_block *child = nir_if_first_then_block(branch);
   if (nir_block_num_preds(child) != 1)
      return false;

   /* Long, single-branch shadow bodies already hide most of this latency. */
   unsigned size = 0, loads = 0;
   bool nested = nir_block_get_following_if(child) != NULL;
   struct er11_address_plan plan = {};
   plan.child = child;
   nir_foreach_instr(i, child) {
      if (++size > 32 && !color && !nested)
         return false;
      if (i->type == nir_instr_type_tex) {
         if (!inner || color <= 2) {
            nir_tex_instr *t = nir_instr_as_tex(i);
            int c = nir_tex_instr_src_index(t, nir_tex_src_coord);
            if (c < 0 || !er11_address_source(&t->src[c].src, &plan))
               return false;
         }
      } else if (color == 3 && !inner && i->type == nir_instr_type_alu &&
                 nir_instr_as_alu(i)->op == nir_op_umul_32x16) {
         /* Share the index multiply without extending both addresses. */
         nir_src stride = nir_src_for_ssa(&nir_instr_as_alu(i)->def);
         if (!er11_address_source(&stride, &plan))
            return false;
      } else if (i->type == nir_instr_type_intrinsic) {
         nir_intrinsic_instr *v = nir_instr_as_intrinsic(i);
         if (v->intrinsic == nir_intrinsic_store_const_ir3 ||
             v->intrinsic == nir_intrinsic_barrier)
            return false;
         if (v->intrinsic != nir_intrinsic_load_ssbo_ir3)
            continue;
         if (nir_src_is_const(v->src[1]) || ++loads > 4)
            return false;
         /* Limit simultaneous live addresses. With three samples, reserve
          * the inner slot for the second vector in a vector/scalar pair.
          */
         bool index = !color || (color == 2 && !inner) ||
                      (color == 4 && !inner && loads == 1) ||
                      (color == 3 && inner && loads == 3 && v->def.num_components > 1);
         if (index && !er11_address_source(&v->src[1], &plan))
            return false;
      }
   }
   if (!loads || (!color && loads != 1) || !plan.count)
      return false;

   /* Commit only complete plans. Every move crosses a single then edge. */
   for (unsigned k = 0; k < plan.count; ++k)
      nir_instr_move(nir_after_block_before_jump(parent), plan.order[k]);
   return true;
}

static inline bool
er11_address_schedule(nir_shader *s, unsigned color, unsigned shadow)
{
   if (s->info.stage != MESA_SHADER_FRAGMENT || !s->info.fs.uses_discard ||
       s->info.writes_memory || s->info.fs.uses_fbfetch_output ||
       (color ? (shadow || color < 2 || color > 4) : shadow != 2))
      return false;

   nir_function_impl *impl = nir_shader_get_entrypoint(s);
   nir_foreach_block(b, impl) {
      if (nir_block_get_following_loop(b))
         return false;
   }
   nir_foreach_block(b, impl) {
      nir_if *branch = nir_block_get_following_if(b);
      if (!branch)
         continue;
      bool sample = false;
      nir_foreach_instr(i, b)
         sample |= i->type == nir_instr_type_tex;
      if (!sample)
         continue;
      bool progress = er11_address_block(b, color, false);
      if (progress && color != 4)
         er11_address_block(nir_if_first_then_block(branch), color, true);
      return nir_progress(progress, impl, nir_metadata_control_flow);
   }
   return false;
}
