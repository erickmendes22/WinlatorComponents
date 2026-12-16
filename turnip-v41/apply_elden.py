# SPDX-License-Identifier: MIT
from pathlib import Path
import sys
root = Path(sys.argv[1])/'src/freedreno/vulkan'
(root/'tu_elden.h').write_bytes(Path(__file__).with_name('tu_elden.h').read_bytes())
def edit(s,a,b):
    if s.count(a)!=1: raise RuntimeError(a)
    return s.replace(a,b)
p=root/'tu_cmd_buffer.cc'
s=p.read_text()
a=s.index('   cmd->state.vertex_buffers.size = 4 *')
b=s.index('   for (uint32_t i = 0; i < cmd->state.max_vbs_bound;',a)
alloc=s[a:s.index('   for (',a)]
s=s[:a]+'''   const unsigned gen = cmd->device->physical_device->info->chip;
   bool rebuild = (gen != 7 && gen != 8) || !cmd->state.vertex_buffers.iova ||
                  cmd->state.vertex_buffers.size != 4 * cmd->state.max_vbs_bound;
   for (uint32_t i = 0; i < bindingCount; i++) {
      uint64_t base = 0;
      uint32_t size = 0;
      if (pBuffers[i] != VK_NULL_HANDLE) {
         struct tu_buffer *buf = tu_buffer_from_handle(pBuffers[i]);
         base = vk_buffer_address(&buf->vk, pOffsets[i]);
         size = vk_buffer_range(&buf->vk, pOffsets[i], pSizes ? pSizes[i] : VK_WHOLE_SIZE);
      }
      rebuild |= er_set_vb(cmd->state.vb[firstBinding + i], base, size);
   }
   // Keep stride updates and any state invalidations. Reuse only the immutable
   // stream belonging to this command buffer. Never cache guest handles.
   if (!rebuild) return;

'''+alloc+s[b:]
for offset in ('lo','offset'):
    s=edit(s, '      for (unsigned i = 0; i < num_units; i++)\n         tu_cs_emit(cs, push_constants[i + '+offset+']);',
           '      tu_cs_emit_array(cs, push_constants + '+offset+', num_units);')
p.write_text('#include "tu_elden.h"\n'+s)
p=root/'tu_descriptor_set.cc'
s=p.read_text()
s=edit(s,'   write_buffer_descriptor_addr<CHIP>(device, dst, &addr);','''   if constexpr (CHIP == A7XX || CHIP == A8XX) {
      const auto *physical = device->physical_device;
      const auto &props = physical->info->props;
      if (addr.address && er_single_ssbo(props.storage_16bit, props.has_isam_v,
                                         props.storage_8bit)) {
         const auto mode = physical->compiler_options.enable_ssbo_emulation ?
            FDL_SSBO_EMULATION_ENABLED : FDL_SSBO_EMULATION_DISABLED;
         fdl6_ssbo_view_init<CHIP>(dst, PIPE_FORMAT_R16_UINT, addr.address,
                                    uint32_t(addr.range), mode);
         return;
      }
   }
   write_buffer_descriptor_addr<CHIP>(device, dst, &addr);''')
p.write_text('#include "tu_elden.h"\n'+s)

# Batch the descriptor state only on draws with no intervening MSAA writes.
p=root/'tu_cmd_buffer.cc'
s=p.read_text()
s=edit(s,'''tu6_emit_descriptor_sets(struct tu_cmd_buffer *cmd,
                         VkPipelineBindPoint bind_point)''','''tu6_emit_descriptor_sets(struct tu_cmd_buffer *cmd,
                         VkPipelineBindPoint bind_point, bool batch_sets = false)''')
s=edit(s,'''      if (!(cmd->state.dirty & TU_CMD_DIRTY_DRAW_STATE)) {
         tu_cs_emit_pkt7(&cmd->draw_cs, CP_SET_DRAW_STATE, 3);''','''      if (!batch_sets && !(cmd->state.dirty & TU_CMD_DIRTY_DRAW_STATE)) {
         tu_cs_emit_pkt7(&cmd->draw_cs, CP_SET_DRAW_STATE, 3);''')
s=edit(s,'''   if (dirty & TU_CMD_DIRTY_DESC_SETS)
      tu6_emit_descriptor_sets<CHIP>(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS);''','''   const bool batch_sets = (dirty & TU_CMD_DIRTY_DESC_SETS) &&
      er_batch_sets(cmd->device->physical_device->info->chip,
                    (dirty | cmd->state.dirty) & TU_CMD_DIRTY_DRAW_STATE,
                    BITSET_TEST(cmd->vk.dynamic_graphics_state.dirty, MESA_VK_DYNAMIC_MS_RASTERIZATION_SAMPLES),
                    BITSET_TEST(cmd->vk.dynamic_graphics_state.dirty, MESA_VK_DYNAMIC_IA_PRIMITIVE_TOPOLOGY),
                    BITSET_TEST(cmd->vk.dynamic_graphics_state.dirty, MESA_VK_DYNAMIC_RS_LINE_MODE),
                    cmd->state.dirty & TU_CMD_DIRTY_TES);
   if (dirty & TU_CMD_DIRTY_DESC_SETS)
      tu6_emit_descriptor_sets<CHIP>(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, batch_sets);''')
s=edit(s,'         util_bitcount(dynamic_draw_state_dirty) +','         unsigned(batch_sets) + util_bitcount(dynamic_draw_state_dirty) +')
s=edit(s,'''      if (dirty & TU_CMD_DIRTY_SHADER_CONSTS)
         tu_cs_emit_draw_state(cs, TU_DRAW_STATE_CONST, cmd->state.shader_const);''','''      if (batch_sets)
         tu_cs_emit_draw_state(cs, TU_DRAW_STATE_DESC_SETS, cmd->state.desc_sets);
      if (dirty & TU_CMD_DIRTY_SHADER_CONSTS)
         tu_cs_emit_draw_state(cs, TU_DRAW_STATE_CONST, cmd->state.shader_const);''')
p.write_text(s)
p=root/'tu_autotune.cc'
s=p.read_text()
s=edit(s,'      algorithm algo = algorithm::DEFAULT;', '''      algorithm algo = device->physical_device->info->chip == 8 ?
         algorithm::PROFILED : algorithm::DEFAULT;''')
p.write_text(s)

s=edit(s,'      return std::nullopt;\n   }();\n\n   if (can_early_return', '''      if (config.is_enabled(algorithm::PROFILED) && pass->attachment_count &&
          rp_state->drawcall_count <= 24 && !cmd_state->per_layer_render_area) {
         unsigned preserved = 0;
         for (unsigned i = 0; i < pass->attachment_count; i++)
            preserved += pass->attachments[i].load && pass->attachments[i].store;
         const auto area = cmd_state->render_areas[0].extent;
         const unsigned cls = er_direct_class(device->physical_device->info->chip, framebuffer->width,
              framebuffer->height, framebuffer->layers, rp_state->drawcall_count, preserved,
              pass->attachment_count, area.width, area.height);
         if (cls) {
            static thread_local unsigned counts[5]{};
            if ((++counts[cls] & 4095u)==1)
               fprintf(stderr,"ER4 direct candidates MRT=%u extended=%u dual=%u atlas=%u\\n",
                       counts[1],counts[2],counts[3],counts[4]);
            early_return_reason = "ER4 resumed attachments";
            return render_mode::SYSMEM;
         }
      }
      return std::nullopt;
   }();

   if (can_early_return''')
p.write_text('#include <cstdio>\n#include "tu_elden.h"\n'+s)
