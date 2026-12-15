#!/usr/bin/env python3
"""A7xx R3: cache immutable input data, never remove GPU state emissions."""
from pathlib import Path
import sys
root = Path(sys.argv[1]).resolve()
def replace_once(path, old, new):
    p = root / path
    s = p.read_text()
    assert s.count(old) == 1, (path, s.count(old), old[:200])
    p.write_text(s.replace(old, new, 1))

h = 'src/freedreno/vulkan/tu_cmd_buffer.h'
c = 'src/freedreno/vulkan/tu_cmd_buffer.cc'
replace_once(h, '#include "tu_tile_config.h"\n', '#include "tu_tile_config.h"\n#include "tu_a7xx_cache.h"\n')
replace_once(h, '   struct tu_draw_state compute_load_state;\n', '''   struct tu_draw_state compute_load_state;
   /* Entries refer only to immutable BOs owned by this recording's sub_cs. */
   tu_a7xx_cache_entry<MAX_PUSH_CONSTANTS_SIZE, sizeof(uint64_t) * MAX_SETS>
      a7xx_compute_consts[4];
   tu_a7xx_cache_entry<sizeof(struct ir3_driver_params_cs), 1>
      a7xx_compute_params[8];
''')
replace_once(c, '   tu_cs_reset(&cmd_buffer->sub_cs);\n', '''   memset(cmd_buffer->state.a7xx_compute_consts, 0,
          sizeof(cmd_buffer->state.a7xx_compute_consts));
   memset(cmd_buffer->state.a7xx_compute_params, 0,
          sizeof(cmd_buffer->state.a7xx_compute_params));
   tu_cs_reset(&cmd_buffer->sub_cs);
''')
replace_once(c, '/* Returns true if stencil may be written when depth test fails.', '''/* Reuse only the immutable constant IB, not the GPU register state. The
 * original CP_INDIRECT_BUFFER still executes on every dispatch. No dependency
 * on the prior compute pipeline surviving blits, graphics, or barriers. */
template <chip CHIP>
static struct tu_draw_state
tu_emit_cached_compute_consts(struct tu_cmd_buffer *cmd)
{
   if (CHIP != A7XX || TU_BREADCRUMBS_ENABLED || cmd->sub_cs.writeable ||
       tu_cs_get_status(&cmd->sub_cs) != VK_SUCCESS)
      return tu_emit_consts<CHIP>(cmd, true);

   const struct tu_shader *shader = cmd->state.shaders[MESA_SHADER_COMPUTE];
   const struct tu_const_state *cs = &shader->const_state;
   const auto &range = cs->push_consts;
   uint32_t lo = range.type == IR3_PUSH_CONSTS_NONE ? 0 : range.lo_dwords;
   uint32_t count = range.type == IR3_PUSH_CONSTS_NONE ? 0 : range.dwords;
   if (lo > ARRAY_SIZE(cmd->push_constants) ||
       count > ARRAY_SIZE(cmd->push_constants) - lo ||
       cs->num_inline_ubos > ARRAY_SIZE(cs->ubos))
      return tu_emit_consts<CHIP>(cmd, true);

   /* Mesh ring addresses are not derived from descriptors. Never cache them. */
   for (unsigned i = 0; i < cs->num_inline_ubos; ++i) {
      if (cs->ubos[i].mesh_ring)
         return tu_emit_consts<CHIP>(cmd, true);
   }

   const struct tu_descriptor_state *desc =
      tu_get_descriptors_state(cmd, VK_PIPELINE_BIND_POINT_COMPUTE);
   size_t desc_bytes = (cs->num_inline_ubos || cs->num_bindless_base_addresses)
      ? sizeof(desc->set_iova) : 0;
   uint64_t id = reinterpret_cast<uintptr_t>(shader);
   uint64_t tag = shader->state.iova;
   auto &entry = cmd->state.a7xx_compute_consts[(id >> 5 ^ tag >> 8) & 3];
   const uint32_t *pc = cmd->push_constants + lo;
   size_t pc_bytes = count * sizeof(uint32_t);
   if (entry.matches(id, tag, pc, pc_bytes, desc->set_iova, desc_bytes)) {
      struct tu_draw_state result = {};
      result.iova = entry.iova;
      result.size = entry.value_size;
      return result;
   }

   struct tu_draw_state result = tu_emit_consts<CHIP>(cmd, true);
   if (!result.writeable && tu_cs_get_status(&cmd->sub_cs) == VK_SUCCESS)
      entry.store(id, tag, pc, pc_bytes, desc->set_iova, desc_bytes,
                  result.iova, result.size);
   return result;
}

/* Returns true if stencil may be written when depth test fails.''')
replace_once(c, '   tu_cs_emit_state_ib(cs, tu_emit_consts<CHIP>(cmd, true));\n', '   tu_cs_emit_state_ib(cs, tu_emit_cached_compute_consts<CHIP>(cmd));\n')
replace_once(c, '''         struct tu_cs_memory consts;
         uint32_t consts_vec4 = DIV_ROUND_UP(num_consts, 4);
         VkResult result = tu_cs_alloc(&cmd->sub_cs, consts_vec4, 4, &consts);
         if (result != VK_SUCCESS) {
            vk_command_buffer_set_error(&cmd->vk, result);
            return;
         }
         memcpy(consts.map, &driver_params, num_consts * sizeof(uint32_t));
         iova = consts.iova;
''', '''         /* Direct driver params are immutable. Reuse only an exact match
          * from this recording, keeping the original CP_LOAD_STATE packet.
          * Indirect dispatches and every synchronization path are unchanged. */
         const size_t bytes = num_consts * sizeof(uint32_t);
         const bool cacheable = CHIP == A7XX && cs == &cmd->cs &&
            !TU_BREADCRUMBS_ENABLED && !cmd->sub_cs.writeable &&
            tu_cs_get_status(&cmd->sub_cs) == VK_SUCCESS;
         auto &entry = cmd->state.a7xx_compute_params[
            (info->blocks[0] ^ (info->blocks[1] << 1) ^ info->blocks[2]) & 7];
         if (cacheable && entry.matches(0, 0, &driver_params, bytes, nullptr, 0)) {
            iova = entry.iova;
         } else {
            struct tu_cs_memory consts;
            uint32_t consts_vec4 = DIV_ROUND_UP(num_consts, 4);
            VkResult result = tu_cs_alloc(&cmd->sub_cs, consts_vec4, 4, &consts);
            if (result != VK_SUCCESS) {
               vk_command_buffer_set_error(&cmd->vk, result);
               return;
            }
            memcpy(consts.map, &driver_params, bytes);
            iova = consts.iova;
            if (cacheable && !consts.writeable)
               entry.store(0, 0, &driver_params, bytes, nullptr, 0, iova, bytes);
         }
''')
(root / 'src/freedreno/vulkan/tu_a7xx_cache.h').write_text((Path(__file__).resolve().parent / 'tu_a7xx_cache.h').read_text())
print('A7xx R3 immutable compute caches applied (6 unique anchors).')
