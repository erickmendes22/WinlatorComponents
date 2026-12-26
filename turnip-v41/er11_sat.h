// SPDX-License-Identifier: MIT
#pragma once
#include "nir/nir_builder.h"

// The fixed function write clamps these channels anyway. NIR fsat maps
// NaN to zero. Keep the original value for every other use of the select.
static inline nir_scalar
er11_sanitized_value(nir_scalar s,bool gow_bits=false)
{
   const nir_scalar none = {};
   if (!nir_scalar_is_alu(s) || nir_scalar_alu_op(s) != nir_op_bcsel)
      return none;
   nir_scalar p = nir_scalar_chase_alu_src(s, 0);
   if (!nir_scalar_is_alu(p))
      return none;
   const nir_op op = nir_scalar_alu_op(p);
   // Binary32 unordered test expressed via integer magnitude bits.
   // Only the same UNORM exports already eligible for the R62 clamp.
   if (gow_bits && op==nir_op_ult) {
      auto limit=nir_scalar_chase_alu_src(p,0);
      auto mag=nir_scalar_chase_alu_src(p,1);
      auto x=nir_scalar_chase_alu_src(s,2);
      auto z=nir_scalar_chase_alu_src(s,1);
      if(x.def->bit_size!=32 || !nir_scalar_is_zero(z) ||
         !nir_scalar_is_const(limit) || nir_scalar_as_uint(limit)!=0x7f800000 ||
         !nir_scalar_is_alu(mag) || nir_scalar_alu_op(mag)!=nir_op_iand ||
         mag.def->bit_size!=32)return none;
      auto mask=nir_scalar_chase_alu_src(mag,1);
      if(nir_scalar_is_const(mask) && nir_scalar_as_uint(mask)==0x7fffffff &&
         nir_scalar_equal(x,nir_scalar_chase_alu_src(mag,0)))return x;
      return none;
   }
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

// Known lower bounds on final normalized exports. Only analyze sources
// for which NaN is impossible. No assumptions about texture or buffer data.
// No propagation through subtracts, mixed signs, fp16, or unknown inputs.
enum class gow_bound : unsigned { unknown, nonnegative, one_or_more };
static inline gow_bound gow_export_bound(nir_scalar s, unsigned &budget)
{
   using B = gow_bound;
   if (!budget || s.def->bit_size != 32)
      return B::unknown;
   --budget;
   if (nir_scalar_is_const(s)) {
      uint64_t raw = nir_scalar_as_uint(s);
      if (raw >= 0x7f800000u)
         return B::unknown;
      return raw >= 0x3f800000u ? B::one_or_more : B::nonnegative;
   }
   if (nir_scalar_is_intrinsic(s)) {
      // Only non-helper fragments can reach the framebuffer. Vulkan
      // framebuffer XY positions are nonnegative. Never assume Z/W.
      auto op = nir_scalar_intrinsic_op(s);
      if (s.comp < 2 && (op == nir_intrinsic_load_frag_coord ||
                         op == nir_intrinsic_load_frag_coord_xy))
         return B::nonnegative;
      return B::unknown;
   }
   if (!nir_scalar_is_alu(s))
      return B::unknown;
   auto op = nir_scalar_alu_op(s);
   if (op == nir_op_u2f32)
      return B::nonnegative;
   if (op != nir_op_fadd && op != nir_op_fmul)
      return B::unknown;
   auto left = nir_scalar_chase_alu_src(s,0);
   auto right = nir_scalar_chase_alu_src(s,1);
   if (nir_scalar_is_const(left)) {
      auto tmp=left; left=right; right=tmp;
   }
   auto r=gow_export_bound(right,budget);
   if (r == B::unknown)
      return B::unknown;
   if (op == nir_op_fmul && r != B::one_or_more)
      return B::unknown;
   auto l=gow_export_bound(left,budget);
   if (l == B::unknown)
      return B::unknown;
   if (op == nir_op_fmul)
      return l == B::one_or_more ? l : B::unknown;
   return l == B::one_or_more || r == B::one_or_more ? B::one_or_more : B::nonnegative;
}

template <bool Five, bool Bits>
static inline bool
er11_saturate_store(nir_builder *b, nir_intrinsic_instr *i, void *data)
{
   if (i->intrinsic != nir_intrinsic_store_deref)
      return false;
   auto *d = nir_src_as_deref(i->src[0]);
   if (!nir_deref_mode_is(d, nir_var_shader_out) || d->deref_type != nir_deref_type_var)
      return false;
   const auto *v = d->var;
   if (v->data.location < FRAG_RESULT_DATA0 ||
       v->data.location > (Bits ? FRAG_RESULT_DATA4 : (Five ? FRAG_RESULT_DATA3 : FRAG_RESULT_DATA2)) ||
       v->data.index || v->data.location_frac || v->type != glsl_vec4_type())
      return false;
   nir_def *value = i->src[1].ssa;
   if (value->bit_size != 32 || value->num_components != 4)
      return false;

   // The GOW47 pipeline key guarantees a two-component floating point
   // target with identity mapping and no blend or logic operations.
   // Preserve all live writes, never rewrite the source for other users.
   nir_scalar lanes[4];
   bool changed = false;
   if (Bits && v->data.location == FRAG_RESULT_DATA4) {
      const unsigned mask = nir_intrinsic_write_mask(i);
      if (!(mask & 3)) return false;
      if (mask & 12) {
         nir_intrinsic_set_write_mask(i,mask & 3);
         *static_cast<unsigned *>(data) += unsigned(bool(mask&4))+unsigned(bool(mask&8));
         changed = true;
      }
   }
   b->cursor = nir_before_instr(&i->instr);
   const auto flags = b->fp_math_ctrl;
   b->fp_math_ctrl = nir_fp_no_fast_math;
   for (unsigned j = 0; j < 4; ++j) {
      lanes[j] = nir_scalar_resolved(value, j);
      if (!(nir_intrinsic_write_mask(i) & (1u << j)))
         continue;
      if (Five && v->data.location == FRAG_RESULT_DATA3 && j >= 2)
         continue;
      nir_scalar x = er11_sanitized_value(lanes[j],Bits);
      if (!x.def)
         continue;
      auto *raw = nir_channel(b,x.def,x.comp);
      nir_def *sat;
      if (Bits && v->data.location >= FRAG_RESULT_DATA3) {
         // Convert only the exact binary32 integer NaN check. Keep infinity,
         // signed zero and every non-NaN payload on this floating output.
         auto test=nir_scalar_chase_alu_src(lanes[j],0);
         if (nir_scalar_alu_op(test)!=nir_op_ult) continue;
         sat=nir_bcsel(b,nir_fneu(b,raw,raw),nir_imm_float(b,0.0f),raw);
      } else {
         unsigned budget=192;
         sat = Bits && gow_export_bound(x,budget)==gow_bound::one_or_more ?
               nir_imm_float(b,1.0f) : nir_fsat(b,raw);
      }
      lanes[j] = nir_get_scalar(sat, 0);
      ++*static_cast<unsigned *>(data);
      changed = true;
   }
   b->fp_math_ctrl = flags;
   if (changed)
      nir_src_rewrite(&i->src[1], nir_vec_scalars(b, lanes, 4));
   return changed;
}

template <bool Five = false, bool Bits = false>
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
            if (Bits && nir_deref_mode_is(d,nir_var_shader_out) &&
                d->deref_type==nir_deref_type_var && d->var->data.location>FRAG_RESULT_DATA4)
               return 0;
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
   if (nir_shader_intrinsics_pass(s, (er11_saturate_store<Five,Bits>), nir_metadata_control_flow, &n))
      NIR_PASS(_, s, nir_opt_dce);
   return n;
}

// Restrict extra work to compact cutouts. Long texture chains can lose
// latency-hiding arithmetic when the sanitizers are removed. Four distinct
// samples are allowed only on branch-heavy G-buffer exports before linking.
static inline bool
er11_cutout_budget(nir_shader *s, bool late, bool &repeat, unsigned *count = nullptr,
                   bool four = false)
{
   repeat = false;
   if (s->info.stage != MESA_SHADER_FRAGMENT || !s->info.fs.uses_discard ||
       s->info.fs.uses_fbfetch_output || s->info.fs.color_is_dual_source ||
       s->info.writes_memory || s->info.io_lowered != late)
      return false;
   unsigned alu = 0, samples = 0;
   unsigned branches = 0;
   nir_variable *bindings[5] = {};
   nir_foreach_block(block, nir_shader_get_entrypoint(s)) {
      if (four && nir_block_get_following_if(block))
         ++branches;
      nir_foreach_instr(ins, block) {
         if (ins->type == nir_instr_type_alu && ++alu > 256)
            return false;
         if (ins->type != nir_instr_type_tex)
            continue;
         auto *tex = nir_instr_as_tex(ins);
         if (samples >= (late ? 3u : 5u) || tex->op != nir_texop_tex ||
             tex->texture_non_uniform || tex->sampler_non_uniform)
            return false;
         if (!late) {
            int idx = nir_tex_instr_src_index(tex, nir_tex_src_texture_deref);
            if (idx < 0)
               return false;
            auto *d = nir_src_as_deref(tex->src[idx].src);
            if (!d || d->deref_type != nir_deref_type_var)
               return false;
            for (unsigned j=0; j<samples; ++j)
               repeat |= bindings[j] == d->var;
            bindings[samples] = d->var;
         }
         ++samples;
      }
   }
   if (count)
      *count = samples;
   return samples && (samples <= 3 || repeat ||
                      (four && !late && samples == 4 && branches >= 6));
}

static inline unsigned
er11_shadow_samples(nir_shader *s)
{
   unsigned samples = 0;
   bool repeated;
   if (s->info.outputs_written || !er11_cutout_budget(s, true, repeated, &samples))
      return 0;
   return samples;
}

// Opaque G-buffer shaders have no kill to hide a texture stall. Restrict
// to straight-line, small layouts. With more resources removing a select
// can cost more in SS/SY delays than it saves in instructions.
static inline bool
er11_opaque_budget(nir_shader *s)
{
   if (s->info.stage != MESA_SHADER_FRAGMENT || s->info.io_lowered ||
       s->info.fs.uses_discard || s->info.fs.uses_fbfetch_output ||
       s->info.fs.color_is_dual_source || s->info.writes_memory)
      return false;
   unsigned alu = 0, samples = 0;
   bool wide = false;
   // Several typed SSBO views can alias a single descriptor.
   nir_foreach_variable_with_modes(v, s, nir_var_mem_ssbo) {
      wide |= v->data.binding >= 4;
      if (v->data.descriptor_set || v->data.binding >= 6 ||
          glsl_type_is_array(v->type))
         return false;
   }
   nir_foreach_block(block, nir_shader_get_entrypoint(s)) {
      if (nir_block_get_following_if(block) || nir_block_get_following_loop(block))
         return false;
      nir_foreach_instr(ins, block) {
         if (ins->type == nir_instr_type_alu && ++alu > 256)
            return false;
         if (ins->type == nir_instr_type_tex) {
            auto *tex = nir_instr_as_tex(ins);
            if (++samples > 3 || tex->op != nir_texop_tex ||
                tex->texture_non_uniform || tex->sampler_non_uniform)
               return false;
         }
      }
   }
   return samples != 0 && (!wide || samples == 3);
}

// For single-sample D16 depth-only cutouts run value numbering before
// lowering and again after early select conversion exposes further CSE.
// Motion and speculative execution are decided by Mesa, with the original
// access flags, derivative rules and control flow.
static inline bool er11_select_cutout(nir_shader *s);

static inline bool
er11_shadow(nir_shader *s)
{
   bool repeated;
   if (s->info.outputs_written || !er11_cutout_budget(s, s->info.io_lowered, repeated))
      return false;
   bool progress = false;
   if (s->info.io_lowered)
      progress |= er11_select_cutout(s);
   progress |= nir_opt_gcm(s, true);
   return progress;
}

static inline unsigned
er11_opt_cutout(nir_shader *s)
{
   bool repeat;
   if (er11_opaque_budget(s))
      return er11_saturate_exports(s);
   if (!er11_cutout_budget(s, false, repeat, nullptr, true))
      return 0;
   const unsigned n = er11_saturate_exports(s);
   // GCM checks full instruction equality and the legal motion range.
   // Sharing a binding alone is never a proof of equivalent samples.
   if (n && repeat)
      NIR_PASS(_, s, nir_opt_gcm, true);
   return n;
}

static inline bool
er11_select_cutout(nir_shader *s)
{
   bool unused;
   if (!er11_cutout_budget(s, true, unused))
      return false;
   // After resource lowering and algebraic simplification some remaining
   // short conditionals can be converted without allowing indirect loads,
   // discards or barriers in the flattened control flow.
   nir_opt_peephole_select_options options = {};
   options.limit = 32;
   options.expensive_alu_ok = true;
   return nir_opt_peephole_select(s, &options);
}

// Distribute a final demote_if(!phi(keep,false)) to the two incoming
// edges. All operations between the incoming edges and the original
// demote are PHIs or the scalar boolean NOT. Never move the discard
// across a texture operation, derivative, load, store or helper query.
static inline bool
er11_split_tail(nir_shader *s, unsigned *scheduled_samples)
{
   *scheduled_samples = 0;
   if (s->info.stage != MESA_SHADER_FRAGMENT || !s->info.io_lowered ||
       !s->info.fs.uses_discard || s->info.fs.uses_fbfetch_output ||
       s->info.fs.color_is_dual_source || s->info.writes_memory)
      return false;

   unsigned samples = 0, alu = 0;
   nir_intrinsic_instr *kill = nullptr;
   auto *impl = nir_shader_get_entrypoint(s);
   nir_foreach_block(block, impl) {
      if (nir_block_get_following_loop(block))
         return false;
      nir_foreach_instr(ins, block) {
         if (ins->type == nir_instr_type_alu) {
            // Leave kernels with remaining NaN test chains on the
            // default scheduling heuristic. They hide different stalls.
            auto *op = nir_instr_as_alu(ins);
            if (++alu > 256 ||
                (op->op == nir_op_fneu && nir_alu_srcs_equal(op, op, 0, 1)))
               return false;
         }
         if (ins->type == nir_instr_type_tex) {
            auto *tex = nir_instr_as_tex(ins);
            if (++samples > 4 || tex->op != nir_texop_tex ||
                tex->texture_non_uniform || tex->sampler_non_uniform)
               return false;
         }
         if (ins->type != nir_instr_type_intrinsic)
            continue;
         auto *intr = nir_instr_as_intrinsic(ins);
         switch (intr->intrinsic) {
         case nir_intrinsic_demote_if:
            if (kill)
               return false;
            kill = intr;
            break;
         case nir_intrinsic_demote:
         case nir_intrinsic_terminate:
         case nir_intrinsic_terminate_if:
            return false;
         default: break;
         }
      }
   }
   if (samples < 2 || !kill)
      return false;

   auto *merge = kill->instr.block;
   auto *inv = nir_instr_prev(&kill->instr);
   if (!inv || inv->type != nir_instr_type_alu)
      return false;
   auto *alu_not = nir_instr_as_alu(inv);
   if (alu_not->op != nir_op_inot || &alu_not->def != kill->src[0].ssa ||
       alu_not->def.bit_size != 1 || alu_not->def.num_components != 1)
      return false;
   auto *prev = nir_instr_prev(inv);
   if (!prev || prev->type != nir_instr_type_phi)
      return false;
   auto *cond = alu_not->src[0].src.ssa;
   if (cond->num_components != 1 || nir_def_instr(cond)->type != nir_instr_type_phi ||
       nir_def_instr(cond)->block != merge)
      return false;
   auto *node = nir_cf_node_prev(&merge->cf_node);
   if (!node || node->type != nir_cf_node_if)
      return false;
   auto *branch = nir_cf_node_as_if(node);
   auto *pass = nir_if_last_then_block(branch);
   auto *fail = nir_if_last_else_block(branch);
   if (pass->successors[0] != merge || fail->successors[0] != merge ||
       pass->successors[1] || fail->successors[1] ||
       nir_block_ends_in_jump(pass) || nir_block_ends_in_jump(fail))
      return false;
   auto *phi = nir_instr_as_phi(nir_def_instr(cond));
   auto *reject = nir_phi_get_src_from_block(phi, fail);
   auto *keep = nir_phi_get_src_from_block(phi, pass)->src.ssa;
   if (!nir_src_is_const(reject->src) || nir_src_as_bool(reject->src))
      return false;
   auto *inner = nir_cf_node_prev(&pass->cf_node);
   if (!inner || inner->type != nir_cf_node_if ||
       nir_cf_node_as_if(inner)->condition.ssa != keep)
      return false;

   // Two samples benefit only from the post-RA ordering hint.
   // Moving the kill here would increase waits. Keep the NIR intact
   // and report no progress even when called repeatedly.
   if (samples == 2) {
      *scheduled_samples = 2;
      return false;
   }

   auto b = nir_builder_create(impl);
   b.cursor = nir_after_block_before_jump(fail);
   nir_demote(&b);
   b.cursor = nir_after_block_before_jump(pass);
   nir_demote_if(&b, nir_inot(&b, keep));
   nir_instr_remove(&kill->instr);
   nir_progress(true, impl, nir_metadata_control_flow);
   NIR_PASS(_, s, nir_opt_dce);
   *scheduled_samples = samples;
   return true;
}

// Skinned vertex shaders can have several short dependent branches.
// Avoid flattening load-heavy code where extra live ranges cost waves.
// Never relax the compiler's bounds, access or speculation rules.
static inline bool
er11_vertex_select(nir_shader *s)
{
   if (s->info.stage != MESA_SHADER_VERTEX || !s->info.io_lowered ||
       s->info.writes_memory || s->info.has_transform_feedback_varyings)
      return false;
   unsigned branches = 0, loads = 0;
   nir_foreach_block(block, nir_shader_get_entrypoint(s)) {
      if (nir_block_get_following_loop(block))
         return false;
      if (nir_block_get_following_if(block))
         ++branches;
      nir_foreach_instr(ins, block) {
         if (ins->type == nir_instr_type_tex)
            return false;
         if (ins->type != nir_instr_type_intrinsic)
            continue;
         auto *intr = nir_instr_as_intrinsic(ins);
         if (intr->intrinsic == nir_intrinsic_load_ssbo) {
            if (!(nir_intrinsic_access(intr) & ACCESS_NON_WRITEABLE) ||
                (nir_intrinsic_access(intr) & (ACCESS_COHERENT | ACCESS_VOLATILE)))
               return false;
            ++loads;
         }
      }
   }
   if (branches < 4 || !loads || loads > 7 * branches)
      return false;
   nir_opt_peephole_select_options options = {};
   options.limit = 32;
   options.indirect_load_ok = true;
   options.expensive_alu_ok = true;
   return nir_opt_peephole_select(s, &options);
}

// Preserve the FP16 output. Restrict to the straight-line profile with
// two sanitized RG exports. Other cases added SS/SY stalls in replay.
static inline unsigned
er14_five_exports(nir_shader *s)
{
   if (s->info.stage != MESA_SHADER_FRAGMENT || s->info.io_lowered ||
       s->info.fs.uses_discard || s->info.fs.uses_fbfetch_output ||
       s->info.writes_memory || s->info.fs.color_is_dual_source)
      return 0;
   unsigned samples = 0, rg = 0;
   nir_foreach_block(block, nir_shader_get_entrypoint(s)) {
      if (nir_block_get_following_if(block) || nir_block_get_following_loop(block))
         return 0;
      nir_foreach_instr(ins, block) {
         if (ins->type == nir_instr_type_tex && ++samples > 12)
            return 0;
         if (ins->type != nir_instr_type_intrinsic)
            continue;
         auto *i = nir_instr_as_intrinsic(ins);
         if (i->intrinsic != nir_intrinsic_store_deref)
            continue;
         auto *d = nir_src_as_deref(i->src[0]);
         if (!nir_deref_mode_is(d, nir_var_shader_out) ||
             d->deref_type != nir_deref_type_var ||
             d->var->data.location != FRAG_RESULT_DATA3 ||
             d->var->data.location_frac || d->var->data.index ||
             d->var->type != glsl_vec4_type())
            continue;
         nir_def *value = i->src[1].ssa;
         if (value->num_components != 4 || value->bit_size != 32)
            continue;
         for (unsigned j = 0; j < 2; ++j)
            if ((nir_intrinsic_write_mask(i) & (1u << j)) &&
                er11_sanitized_value(nir_scalar_resolved(value, j)).def)
               rg |= 1u << j;
      }
   }
   if (samples != 12 || rg != 3)
      return 0;
   return er11_saturate_exports<true>(s);
}
