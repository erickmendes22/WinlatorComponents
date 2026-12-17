/* SPDX-License-Identifier: MIT */
#pragma once

static inline nir_alu_instr *
er13_op(nir_def *def, nir_op op)
{
   if (def->num_components != 1 || nir_def_instr(def)->type != nir_instr_type_alu)
      return NULL;
   nir_alu_instr *a = nir_instr_as_alu(nir_def_instr(def));
   if (a->op != op)
      return NULL;
   for (unsigned k = 0; k < nir_op_infos[op].num_inputs; ++k) {
      if (a->src[k].src.ssa->num_components != 1 || a->src[k].swizzle[0])
         return NULL;
   }
   return a;
}

static inline bool
er13_zero(nir_src s)
{
   return nir_src_is_const(s) && nir_src_as_uint(s) == 0;
}

/* On the else edge of !(x != 0 && test), x is nonzero. Thus
 *   0 == phi(then: b2i32(keep), else: icsel_eqz(x, other, 1))
 * is exactly !phi(then: keep, else: true). No texture, floating point
 * operation, derivative or discard is moved or approximated. */
static inline bool
er13_shadow(nir_shader *s)
{
   if (s->info.stage != MESA_SHADER_FRAGMENT || !s->info.fs.uses_discard ||
       s->info.outputs_written || s->info.writes_memory)
      return false;

   nir_function_impl *impl = nir_shader_get_entrypoint(s);
   nir_foreach_block(join, impl) {
      nir_cf_node *prev = nir_cf_node_prev(&join->cf_node);
      if (!prev || prev->type != nir_cf_node_if || nir_block_num_preds(join) != 2)
         continue;
      nir_if *branch = nir_cf_node_as_if(prev);
      nir_block *yes = nir_if_last_then_block(branch);
      nir_block *no = nir_if_last_else_block(branch);
      if (yes->successors[0] != join || no->successors[0] != join ||
          yes->successors[1] || no->successors[1] ||
          nir_block_ends_in_jump(yes) || nir_block_ends_in_jump(no) ||
          branch->condition.ssa->bit_size != 1)
         continue;
      nir_alu_instr *inv = er13_op(branch->condition.ssa, nir_op_inot);
      nir_alu_instr *both = inv ? er13_op(inv->src[0].src.ssa, nir_op_iand) : NULL;
      if (!both)
         continue;

      nir_foreach_instr(i, join) {
         if (i->type == nir_instr_type_phi)
            continue;
         if (i->type != nir_instr_type_alu)
            break;
         nir_alu_instr *cmp = nir_instr_as_alu(i);
         if (!er13_op(&cmp->def, nir_op_ieq) || cmp->def.bit_size != 1 ||
             !er13_zero(cmp->src[0].src))
            break;
         nir_def *v = cmp->src[1].src.ssa;
         if (v->bit_size != 32 || nir_def_instr(v)->type != nir_instr_type_phi ||
             nir_def_instr(v)->block != join || !list_is_singular(&v->uses))
            break;
         nir_phi_instr *phi = nir_instr_as_phi(nir_def_instr(v));
         nir_def *a = nir_phi_get_src_from_block(phi, yes)->src.ssa;
         nir_def *b = nir_phi_get_src_from_block(phi, no)->src.ssa;
         nir_alu_instr *conv = er13_op(a, nir_op_b2i32);
         nir_alu_instr *sel = er13_op(b, nir_op_icsel_eqz);
         if (!conv || conv->src[0].src.ssa->bit_size != 1 || !sel ||
             !nir_src_is_const(sel->src[2].src) ||
             nir_src_as_uint(sel->src[2].src) != 1)
            break;

         bool proven = false;
         for (unsigned k = 0; k < 2; ++k) {
            nir_alu_instr *ne = er13_op(both->src[k].src.ssa, nir_op_ine);
            proven |= ne && er13_zero(ne->src[1].src) &&
                      ne->src[0].src.ssa == sel->src[0].src.ssa;
         }
         if (!proven)
            break;

         nir_builder builder = nir_builder_create(impl);
         nir_phi_instr *n = nir_phi_instr_create(s);
         nir_def_init(&n->instr, &n->def, 1, 1);
         nir_phi_instr_add_src(n, yes, conv->src[0].src.ssa);
         builder.cursor = nir_after_block(no);
         nir_phi_instr_add_src(n, no, nir_imm_bool(&builder, true));
         builder.cursor = nir_before_instr(i);
         nir_builder_instr_insert(&builder, &n->instr);
         nir_def_rewrite_uses(&cmp->def, nir_inot(&builder, &n->def));
         nir_progress(true, impl, nir_metadata_control_flow);
         nir_opt_dce(s);
         return true;
      }
   }
   return false;
}

/* Extra live values are costly when a cutout already has several
 * dynamically indexed vector loads. Ignore preamble constants. */
static inline bool
er13_vector_chain(nir_shader *s)
{
   unsigned vectors = 0;
   nir_foreach_block(block, nir_shader_get_entrypoint(s)) {
      nir_foreach_instr(i, block) {
         if (i->type != nir_instr_type_intrinsic)
            continue;
         nir_intrinsic_instr *v = nir_instr_as_intrinsic(i);
         if (v->intrinsic == nir_intrinsic_load_ssbo_ir3 &&
             v->def.num_components > 1 && !nir_src_is_const(v->src[1]) &&
             ++vectors >= 3)
            return true;
      }
   }
   return false;
}

/* Sink inputs only on long chains of normalizations.
 * Shorter cutouts need the original instructions to hide latency. */
static inline bool
er13_normalizations(nir_shader *s)
{
   unsigned rsqs = 0;
   nir_foreach_block(block, nir_shader_get_entrypoint(s)) {
      nir_foreach_instr(i, block) {
         if (i->type == nir_instr_type_alu &&
             nir_instr_as_alu(i)->op == nir_op_frsq && ++rsqs >= 3)
            return true;
      }
   }
   return false;
}

/* Reassociate only scalar booleans. Pair the short alpha tests, leaving
 * the longer inverted coverage expression for the other branch operand.
 * No comparisons are inverted (unordered floats retain their meaning).
 * The condition and any demote using its complement stay in place. */
static inline bool
er14_balance_mask(nir_shader *s)
{
   if (s->info.stage != MESA_SHADER_FRAGMENT || !s->info.fs.uses_discard ||
       s->info.writes_memory || s->info.fs.uses_fbfetch_output)
      return false;

   nir_function_impl *impl = nir_shader_get_entrypoint(s);
   bool distance_test = false;
   nir_foreach_block(block, impl) {
      nir_if *branch = nir_block_get_following_if(block);
      if (!branch)
         continue;

      /* Restrict the scheduling change to a preceding texture block
       * with a square root. Shorter cutouts hide different latencies. */
      if (!distance_test) {
         bool tex = false, root = false;
         nir_foreach_instr(i, block) {
            tex |= i->type == nir_instr_type_tex;
            root |= i->type == nir_instr_type_alu &&
                    nir_instr_as_alu(i)->op == nir_op_fsqrt;
         }
         distance_test = tex && root;
         continue;
      }

      if (branch->condition.ssa->bit_size != 1)
         continue;
      nir_alu_instr *inv = er13_op(branch->condition.ssa, nir_op_inot);
      nir_alu_instr *outer = inv ? er13_op(inv->src[0].src.ssa, nir_op_ior) : NULL;
      if (!outer || outer->instr.block != block)
         continue;
      nir_alu_instr *inner = er13_op(outer->src[1].src.ssa, nir_op_ior);
      if (!inner || inner->instr.block != block || !list_is_singular(&inner->def.uses))
         continue;
      nir_def *a = outer->src[0].src.ssa;
      nir_def *b = inner->src[0].src.ssa;
      nir_def *c = inner->src[1].src.ssa;
      if (!er13_op(a, nir_op_iand) || !er13_op(c, nir_op_inot))
         continue;

      nir_builder builder = nir_builder_create(impl);
      builder.cursor = nir_before_instr(&outer->instr);
      nir_def *ab = nir_ior(&builder, a, b);
      nir_def_rewrite_uses(&outer->def, nir_ior(&builder, c, ab));
      nir_instr_remove(&outer->instr);
      nir_instr_remove(&inner->instr);
      return nir_progress(true, impl, nir_metadata_control_flow);
   }
   return false;
}

/* !phi(!failure, constant) == phi(failure, !constant). Only change
 * a single-use boolean phi feeding the final demote predicate. Keep
 * the merge, all sample positions and all side effects unchanged. */
static inline bool
er14_shadow_polarity(nir_shader *s)
{
   if (s->info.stage != MESA_SHADER_FRAGMENT || !s->info.fs.uses_discard ||
       s->info.outputs_written || s->info.writes_memory)
      return false;

   nir_function_impl *impl = nir_shader_get_entrypoint(s);
   nir_foreach_block(block, impl) {
      nir_foreach_instr(i, block) {
         if (i->type != nir_instr_type_intrinsic)
            continue;
         nir_intrinsic_instr *demote = nir_instr_as_intrinsic(i);
         if (demote->intrinsic != nir_intrinsic_demote_if)
            continue;
         nir_alu_instr *inv = er13_op(demote->src[0].ssa, nir_op_inot);
         if (!inv || !list_is_singular(&inv->def.uses))
            continue;
         nir_def *v = inv->src[0].src.ssa;
         if (v->bit_size != 1 || nir_def_instr(v)->type != nir_instr_type_phi ||
             nir_def_instr(v)->block != block || !list_is_singular(&v->uses))
            continue;

         nir_phi_instr *phi = nir_instr_as_phi(nir_def_instr(v));
         nir_phi_src *value = NULL, *constant = NULL;
         unsigned count = 0;
         nir_foreach_phi_src(src, phi) {
            if (nir_src_is_const(src->src))
               constant = src;
            else
               value = src;
            ++count;
         }
         if (count != 2 || !value || !constant)
            continue;
         nir_alu_instr *neg = er13_op(value->src.ssa, nir_op_inot);
         if (!neg)
            continue;

         nir_builder builder = nir_builder_create(impl);
         builder.cursor = nir_after_block_before_jump(constant->pred);
         nir_def *other = nir_imm_bool(&builder, !nir_src_as_bool(constant->src));
         nir_src_rewrite(&value->src, neg->src[0].src.ssa);
         nir_src_rewrite(&constant->src, other);
         nir_def_rewrite_uses(&inv->def, v);
         nir_progress(true, impl, nir_metadata_control_flow);
         nir_opt_dce(s);
         return true;
      }
   }
   return false;
}
