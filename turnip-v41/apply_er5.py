# SPDX-License-Identifier: MIT
from pathlib import Path
import sys
root=Path(sys.argv[1])
def sub(n,a,b):
 p=root/n
 s=p.read_text()
 assert s.count(a)==1,(n,a)
 p.write_text(s.replace(a,b))
h='tu_descriptor_set.h'
d='tu_descriptor_set.cc'
c='tu_cmd_buffer.cc'
sub(h,'   uint32_t host_size;', '''   uint32_t host_size;
   // Command-buffer-owned, valid only until reset, never free as host storage.
   const void *er_last_push;''')
sub(h,'   uint32_t entry_count;\n   VkPipelineBindPoint bind_point;', '''   uint32_t entry_count;
   uint32_t er_complete_bytes;
   VkPipelineBindPoint bind_point;''')
sub(d,'#include "tu_descriptor_set.h"','#include "tu_descriptor_set.h"\n#include "er_push.h"')
sub(d,'   assert(j == dst_entry_count);','''   assert(j == dst_entry_count);
   const auto &er_props = device->physical_device->info->props;
   templ->er_complete_bytes =
      device->physical_device->info->chip == 8 &&
      pCreateInfo->templateType == VK_DESCRIPTOR_UPDATE_TEMPLATE_TYPE_PUSH_DESCRIPTORS_KHR &&
      pCreateInfo->pipelineBindPoint == VK_PIPELINE_BIND_POINT_GRAPHICS &&
      er_full_push(templ, set_layout->size,
                   er_single_ssbo(er_props.storage_16bit, er_props.has_isam_v, er_props.storage_8bit))
         ? set_layout->size : 0;''')
sub(c,'   if (set->layout == layout)\n      return VK_SUCCESS;', '''   if (set->layout == layout)
      return VK_SUCCESS;
   if (set->er_last_push)
      memcpy(set->mapped_ptr, set->er_last_push, set->layout->size);
   set->er_last_push = nullptr;''')
sub(c,'   tu_update_descriptor_sets<CHIP>(cmd->device, tu_descriptor_set_to_handle(set),','''   if (set->er_last_push) {
      memcpy(set->mapped_ptr, set->er_last_push, layout->size);
      set->er_last_push = nullptr;
   }
   tu_update_descriptor_sets<CHIP>(cmd->device, tu_descriptor_set_to_handle(set),''')
s=(root/c).read_text()
a=s.index('   tu_update_descriptor_set_with_template<CHIP>(')
b=s.index('   set->va = set_mem.iova;',a)
body=s[a:s.index('   memcpy(set_mem.map',a)]
sub(c,s[a:b],'''   const bool direct = templ->er_complete_bytes && templ->er_complete_bytes == layout->size;
   auto *host = set->mapped_ptr;
   if (direct)
      set->mapped_ptr = static_cast<uint32_t *>(set_mem.map);
   else if (set->er_last_push)
      memcpy(host, set->er_last_push, layout->size);
'''+body+'''   set->mapped_ptr = host;
   set->er_last_push = direct ? set_mem.map : nullptr;
   if (!direct)
      memcpy(set_mem.map, host, layout->size);
''')
(root/'er_push.h').write_bytes(Path(__file__).with_name('er_push.h').read_bytes())
# No prior bytes can survive a complete overwrite, including a layout
# switch. Drop the reference before the layout helper reads uncached memory.
s=(root/c).read_text()
i=s.index('   result = tu_push_descriptor_set_update_layout',s.index('tu_CmdPushDescriptorSetWithTemplate2KHR('))
s=s[:i]+'''   if (templ->er_complete_bytes && templ->er_complete_bytes == layout->size)
      set->er_last_push = nullptr;

'''+s[i:]
(root/c).write_text(s)
