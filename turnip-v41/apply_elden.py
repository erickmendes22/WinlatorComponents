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
   if (!rebuild) {
      cmd->state.dirty |= TU_CMD_DIRTY_VERTEX_BUFFERS;
      return;
   }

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
