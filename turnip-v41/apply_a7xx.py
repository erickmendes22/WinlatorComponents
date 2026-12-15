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

# R2: direct compute emission, small SYSMEM binning, timed render-mode selection.
edits = [
  [
    "src/freedreno/vulkan/tu_cmd_buffer.cc",
    "template <chip CHIP>\nstatic struct tu_draw_state\ntu_emit_consts(struct tu_cmd_buffer *cmd, bool compute)\n{\n   uint32_t dwords = 0;\n   const struct tu_push_constant_range *shared_consts =\n      compute ? &cmd->state.shaders[MESA_SHADER_COMPUTE]->const_state.push_consts :\n      &cmd->state.program->shared_consts;\n\n   dwords = tu6_const_size(cmd, shared_consts, compute);\n\n   if (dwords == 0)\n      return (struct tu_draw_state) {};\n\n   struct tu_cs cs;\n   tu_cs_begin_sub_stream(&cmd->sub_cs, dwords, &cs);\n\n   if (shared_consts->type == IR3_PUSH_CONSTS_SHARED) {\n      tu6_emit_shared_consts(&cs, shared_consts, cmd->push_constants, compute);\n   } else if (shared_consts->type == IR3_PUSH_CONSTS_SHARED_PREAMBLE) {\n      tu7_emit_shared_preamble_consts<CHIP>(&cs, shared_consts, cmd->push_constants);\n   }\n\n   if (compute) {\n      tu6_emit_per_stage_push_consts(\n         &cs, &cmd->state.shaders[MESA_SHADER_COMPUTE]->const_state,\n         cmd->state.shaders[MESA_SHADER_COMPUTE]->variant->const_state,\n         MESA_SHADER_COMPUTE, cmd->push_constants);\n      tu_emit_inline_ubo(\n         &cs, &cmd->state.shaders[MESA_SHADER_COMPUTE]->const_state,\n         cmd->state.shaders[MESA_SHADER_COMPUTE]->variant->const_state,\n         cmd->state.shaders[MESA_SHADER_COMPUTE]->variant->constlen,\n         MESA_SHADER_COMPUTE,\n         tu_get_descriptors_state(cmd, VK_PIPELINE_BIND_POINT_COMPUTE));\n      tu_emit_bindless_base_addresses(\n         &cs, &cmd->state.shaders[MESA_SHADER_COMPUTE]->const_state,\n         cmd->state.shaders[MESA_SHADER_COMPUTE]->variant->const_state,\n         MESA_SHADER_COMPUTE,\n         tu_get_descriptors_state(cmd, VK_PIPELINE_BIND_POINT_COMPUTE));\n   } else {\n      struct tu_descriptor_state *descriptors =\n         tu_get_descriptors_state(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS);\n      for (uint32_t type = MESA_SHADER_VERTEX; type <= MESA_SHADER_FRAGMENT; type++) {\n         const struct tu_program_descriptor_linkage *link =\n            &cmd->state.program->link[type];\n         tu6_emit_per_stage_push_consts(&cs, &link->tu_const_state,\n                                        &link->const_state,\n                                        static_cast<mesa_shader_stage>(type),\n                                        cmd->push_constants);\n         tu_emit_inline_ubo(&cs, &link->tu_const_state,\n                            &link->const_state, link->constlen,\n                            static_cast<mesa_shader_stage>(type), descriptors);\n         tu_emit_bindless_base_addresses(&cs, &link->tu_const_state,\n                                         &link->const_state,\n                                         static_cast<mesa_shader_stage>(type),\n                                         descriptors);\n      }\n   }\n\n   return tu_cs_end_draw_state(&cmd->sub_cs, &cs);\n}\n",
    "template <chip CHIP>\nstatic struct tu_draw_state\ntu_emit_consts(struct tu_cmd_buffer *cmd, bool compute)\n{\n   uint32_t dwords = 0;\n   const struct tu_push_constant_range *shared_consts =\n      compute ? &cmd->state.shaders[MESA_SHADER_COMPUTE]->const_state.push_consts :\n      &cmd->state.program->shared_consts;\n\n   dwords = tu6_const_size(cmd, shared_consts, compute);\n\n   if (dwords == 0)\n      return (struct tu_draw_state) {};\n\n   /* Dispatch constants are consumed immediately, unlike graphics draw state.\n    * On A7xx emit them in the parent command stream: no suballocation,\n    * CP_INDIRECT_BUFFER, or separate IB fetch for each dispatch. */\n   struct tu_cs sub;\n   const bool direct = CHIP == A7XX && compute;\n   struct tu_cs *cs = direct ? &cmd->cs : &sub;\n   if (!direct)\n      tu_cs_begin_sub_stream(&cmd->sub_cs, dwords, cs);\n\n   if (shared_consts->type == IR3_PUSH_CONSTS_SHARED) {\n      tu6_emit_shared_consts(cs, shared_consts, cmd->push_constants, compute);\n   } else if (shared_consts->type == IR3_PUSH_CONSTS_SHARED_PREAMBLE) {\n      tu7_emit_shared_preamble_consts<CHIP>(cs, shared_consts, cmd->push_constants);\n   }\n\n   if (compute) {\n      tu6_emit_per_stage_push_consts(\n         cs, &cmd->state.shaders[MESA_SHADER_COMPUTE]->const_state,\n         cmd->state.shaders[MESA_SHADER_COMPUTE]->variant->const_state,\n         MESA_SHADER_COMPUTE, cmd->push_constants);\n      tu_emit_inline_ubo(\n         cs, &cmd->state.shaders[MESA_SHADER_COMPUTE]->const_state,\n         cmd->state.shaders[MESA_SHADER_COMPUTE]->variant->const_state,\n         cmd->state.shaders[MESA_SHADER_COMPUTE]->variant->constlen,\n         MESA_SHADER_COMPUTE,\n         tu_get_descriptors_state(cmd, VK_PIPELINE_BIND_POINT_COMPUTE));\n      tu_emit_bindless_base_addresses(\n         cs, &cmd->state.shaders[MESA_SHADER_COMPUTE]->const_state,\n         cmd->state.shaders[MESA_SHADER_COMPUTE]->variant->const_state,\n         MESA_SHADER_COMPUTE,\n         tu_get_descriptors_state(cmd, VK_PIPELINE_BIND_POINT_COMPUTE));\n   } else {\n      struct tu_descriptor_state *descriptors =\n         tu_get_descriptors_state(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS);\n      for (uint32_t type = MESA_SHADER_VERTEX; type <= MESA_SHADER_FRAGMENT; type++) {\n         const struct tu_program_descriptor_linkage *link =\n            &cmd->state.program->link[type];\n         tu6_emit_per_stage_push_consts(cs, &link->tu_const_state,\n                                        &link->const_state,\n                                        static_cast<mesa_shader_stage>(type),\n                                        cmd->push_constants);\n         tu_emit_inline_ubo(cs, &link->tu_const_state,\n                            &link->const_state, link->constlen,\n                            static_cast<mesa_shader_stage>(type), descriptors);\n         tu_emit_bindless_base_addresses(cs, &link->tu_const_state,\n                                         &link->const_state,\n                                         static_cast<mesa_shader_stage>(type),\n                                         descriptors);\n      }\n   }\n\n   if (direct)\n      return (struct tu_draw_state) {};\n   return tu_cs_end_draw_state(&cmd->sub_cs, cs);\n}\n"
  ],
  [
    "src/freedreno/vulkan/tu_cmd_buffer.cc",
    "      unsigned lo = const_state->push_consts.lo_dwords;\n      for (unsigned i = 0; i < num_units; i++)\n         tu_cs_emit(cs, push_constants[i + lo]);",
    "      unsigned lo = const_state->push_consts.lo_dwords;\n      if (cs->device->physical_device->info->chip == A7XX &&\n          cs->mode == TU_CS_MODE_GROW && !TU_BREADCRUMBS_ENABLED) {\n         tu_cs_emit_array(cs, push_constants + lo, num_units);\n      } else {\n         for (unsigned i = 0; i < num_units; i++)\n            tu_cs_emit(cs, push_constants[i + lo]);\n      }"
  ],
  [
    "src/freedreno/vulkan/tu_cmd_buffer.cc",
    "      for (unsigned i = 0; i < num_units; i++)\n         tu_cs_emit(cs, push_constants[i + offset]);",
    "      if (cs->device->physical_device->info->chip == A7XX &&\n          cs->mode == TU_CS_MODE_GROW && !TU_BREADCRUMBS_ENABLED) {\n         tu_cs_emit_array(cs, push_constants + offset, num_units);\n      } else {\n         for (unsigned i = 0; i < num_units; i++)\n            tu_cs_emit(cs, push_constants[i + offset]);\n      }"
  ],
  [
    "src/freedreno/vulkan/tu_cmd_buffer.cc",
    "      if (tu7_emit_concurrent_binning_start(cmd, cs, false)) {\n         tu7_emit_concurrent_binning_sysmem<CHIP>(cmd, cs);",
    "      /* V41 disables concurrent binning on A8xx to avoid its overhead.\n       * For A7xx use the already-supported non-CB LRZ path only for small\n       * SYSMEM passes; retain CB for larger and all GMEM passes. */\n      const bool tiny_sysmem = CHIP == A7XX &&\n         !TU_DEBUG(FORCE_CONCURRENT_BINNING) &&\n         cmd->state.rp.drawcall_count < 5;\n      if (tu7_emit_concurrent_binning_start(cmd, cs, tiny_sysmem)) {\n         tu7_emit_concurrent_binning_sysmem<CHIP>(cmd, cs);"
  ],
  [
    "src/freedreno/vulkan/tu_autotune.cc",
    "#include \"tu_pass.h\"\n",
    "#include \"tu_pass.h\"\n#include \"tu_a7xx_autotune_policy.h\"\n"
  ],
  [
    "src/freedreno/vulkan/tu_autotune.cc",
    "   DEFAULT = BANDWIDTH, /* Default algorithm, used if no other is specified. */",
    "   A7XX_ADAPTIVE = 5, /* Bandwidth prior, bounded GPU-time exploration. */\n   DEFAULT = BANDWIDTH, /* Default algorithm, used if no other is specified. */"
  ],
  [
    "src/freedreno/vulkan/tu_autotune.cc",
    "      if (algo == algorithm::BANDWIDTH) {\n         metric_flags |= static_cast<uint8_t>(metric_flag::SAMPLES);\n      } else if (algo == algorithm::PROFILED || algo == algorithm::PROFILED_IMM) {\n         metric_flags |= static_cast<uint8_t>(metric_flag::TS);\n      }",
    "      if (algo == algorithm::BANDWIDTH || algo == algorithm::A7XX_ADAPTIVE)\n         metric_flags |= static_cast<uint8_t>(metric_flag::SAMPLES);\n      if (algo == algorithm::PROFILED || algo == algorithm::PROFILED_IMM ||\n          algo == algorithm::A7XX_ADAPTIVE)\n         metric_flags |= static_cast<uint8_t>(metric_flag::TS);"
  ],
  [
    "src/freedreno/vulkan/tu_autotune.cc",
    "      ALGO_STR(BANDWIDTH);\n      ALGO_STR(PROFILED);",
    "      ALGO_STR(BANDWIDTH);\n      ALGO_STR(A7XX_ADAPTIVE);\n      ALGO_STR(PROFILED);"
  ],
  [
    "src/freedreno/vulkan/tu_autotune.cc",
    "   if (TU_DEBUG(STARTUP))\n      mesa_logi(\"TU_AUTOTUNE: %s\", at_config.to_string().c_str());\n\n   return at_config;",
    "   config_t result = at_config;\n   /* Do not change explicit env/drirc requests or other GPU generations.\n    * The static environment parsing remains common, but default selection\n    * is made for this physical device. */\n   if (device->physical_device->info->chip == A7XX &&\n       result.is_enabled(algorithm::BANDWIDTH) &&\n       !os_get_option(\"TU_AUTOTUNE_ALGO\") &&\n       (!device->instance->drirc.perf.autotune_algo ||\n        !device->instance->drirc.perf.autotune_algo[0]))\n      result.set_algo(algorithm::A7XX_ADAPTIVE);\n\n   if (TU_DEBUG(STARTUP))\n      mesa_logi(\"TU_AUTOTUNE: %s\", result.to_string().c_str());\n\n   return result;"
  ],
  [
    "src/freedreno/vulkan/tu_autotune.cc",
    "   adaptive_average<uint64_t> sysmem_rp_average;\n   adaptive_average<uint64_t> gmem_rp_average;",
    "   adaptive_average<uint64_t> sysmem_rp_average;\n   adaptive_average<uint64_t> gmem_rp_average;\n\n   /* Updated on the submit thread; selection may occur on recording threads. */\n   std::atomic<uint32_t> a7xx_choice {0};\n   std::atomic<uint32_t> a7xx_recordings {0};"
  ],
  [
    "src/freedreno/vulkan/tu_autotune.cc",
    "   void process(rp_entry &entry, tu_autotune &at)\n   {",
    "   render_mode a7xx_select(render_mode prior)\n   {\n      const uint32_t choice = a7xx_choice.load(std::memory_order_relaxed);\n      const uint32_t n = a7xx_recordings.fetch_add(1, std::memory_order_relaxed);\n      const bool sysmem = tu_a7xx_choose_sysmem(prior == render_mode::SYSMEM,\n                                               choice, n);\n      return sysmem ? render_mode::SYSMEM : render_mode::GMEM;\n   }\n\n   void process(rp_entry &entry, tu_autotune &at)\n   {"
  ],
  [
    "src/freedreno/vulkan/tu_autotune.cc",
    "      if (entry_config.test(metric_flag::SAMPLES) && at_config.is_enabled(algorithm::BANDWIDTH))\n         bandwidth.update(entry.get_samples_passed());\n      if (entry_config.test(metric_flag::TS)) {",
    "      const bool a7xx = at_config.is_enabled(algorithm::A7XX_ADAPTIVE);\n      if (entry_config.test(metric_flag::SAMPLES) &&\n          (at_config.is_enabled(algorithm::BANDWIDTH) || a7xx))\n         bandwidth.update(entry.get_samples_passed());\n      if (entry_config.test(metric_flag::TS)) {\n         /* Discard missing or implausible timestamps (e.g. device reset)\n          * rather than selecting a rendering mode from bogus measurements. */\n         if (a7xx && (!entry.get_rp_duration() ||\n                      entry.get_rp_duration() > ALWAYS_ON_FREQUENCY_HZ))\n            return;"
  ],
  [
    "src/freedreno/vulkan/tu_autotune.cc",
    "         if (at_config.is_enabled(algorithm::PROFILED) || at_config.is_enabled(algorithm::PROFILED_IMM)) {\n            profiled.update(*this, at_config.is_enabled(algorithm::PROFILED_IMM));\n         }",
    "         if (at_config.is_enabled(algorithm::PROFILED) || at_config.is_enabled(algorithm::PROFILED_IMM)) {\n            profiled.update(*this, at_config.is_enabled(algorithm::PROFILED_IMM));\n         }\n         if (a7xx && entry_config.is_enabled(algorithm::A7XX_ADAPTIVE)) {\n            const uint32_t old = a7xx_choice.load(std::memory_order_relaxed);\n            a7xx_choice.store(tu_a7xx_preference(sysmem_rp_average.count,\n                                               gmem_rp_average.count,\n                                               sysmem_rp_average.get(),\n                                               gmem_rp_average.get(), old),\n                              std::memory_order_relaxed);\n         }"
  ],
  [
    "src/freedreno/vulkan/tu_autotune.cc",
    "         if (at_config.is_enabled(algorithm::PROFILED) || at_config.is_enabled(algorithm::PROFILED_IMM)) {\n            profiled.update(*this, at_config.is_enabled(algorithm::PROFILED_IMM));\n         }\n         if (a7xx && entry_config.is_enabled(algorithm::A7XX_ADAPTIVE)) {\n            const uint32_t old = a7xx_choice.load(std::memory_order_relaxed);\n            a7xx_choice.store(tu_a7xx_preference(sysmem_rp_average.count,\n                                               gmem_rp_average.count,\n                                               sysmem_rp_average.get(),\n                                               gmem_rp_average.get(), old),\n                              std::memory_order_relaxed);\n         }",
    "         if (at_config.is_enabled(algorithm::PROFILED) || at_config.is_enabled(algorithm::PROFILED_IMM)) {\n            profiled.update(*this, at_config.is_enabled(algorithm::PROFILED_IMM));\n         }\n         if (a7xx && entry_config.is_enabled(algorithm::A7XX_ADAPTIVE) &&\n             sysmem_rp_average.count >= 4 && gmem_rp_average.count >= 4) {\n            const uint32_t old = a7xx_choice.load(std::memory_order_relaxed);\n            a7xx_choice.store(tu_a7xx_preference(sysmem_rp_average.count,\n                                               gmem_rp_average.count,\n                                               sysmem_rp_average.get(),\n                                               gmem_rp_average.get(), old),\n                              std::memory_order_relaxed);\n         }"
  ],
  [
    "src/freedreno/vulkan/tu_autotune.cc",
    "   rp_history_handle history_handle = find_or_create_rp_history(key);\n   rp_history &history = *history_handle;",
    "   /* Distinguish changing draw counts instead of pooling timing samples\n    * from different amounts of work. Preserve the preemption key space. */\n   if (config.is_enabled(algorithm::A7XX_ADAPTIVE) &&\n       !config.test(mod_flag::PREEMPT_OPTIMIZE))\n      key = rp_key(key, rp_state->drawcall_count);\n\n   rp_history_handle history_handle = find_or_create_rp_history(key);\n   rp_history &history = *history_handle;"
  ],
  [
    "src/freedreno/vulkan/tu_autotune.cc",
    "   if (config.is_enabled(algorithm::BANDWIDTH))\n      return history.bandwidth.get_optimal_mode(history, cmd_state, pass, framebuffer, rp_state);",
    "   if (config.is_enabled(algorithm::A7XX_ADAPTIVE)) {\n      const auto prior = history.bandwidth.get_optimal_mode(history, cmd_state, pass, framebuffer, rp_state);\n      return history.a7xx_select(prior);\n   }\n\n   if (config.is_enabled(algorithm::BANDWIDTH))\n      return history.bandwidth.get_optimal_mode(history, cmd_state, pass, framebuffer, rp_state);"
  ]
]
for path, old, new in edits:
    replace_once(path, old, new)
(root / "src/freedreno/vulkan/tu_a7xx_autotune_policy.h").write_text((Path(__file__).resolve().parent / "tu_a7xx_autotune_policy.h").read_text())
print("A7xx R2: direct compute constants, small SYSMEM CB policy, bounded measured GMEM/SYSMEM selection")
