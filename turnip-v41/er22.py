# SPDX-License-Identifier: MIT
"""Restore ER16 render mode selection on both A840 variants and A850."""
from pathlib import Path
import sys
vk=Path('src/freedreno/vulkan')
p=vk/'tu_autotune.cc'
out=Path(sys.argv[2])
s=p.read_text()
if sys.argv[1]=='capture':
    (out/'er16-mode.inc').write_text(s)
    sys.exit()
old=(out/'er16-mode.inc').read_text()
(out/'er21-mode.inc').write_text(s)
def replace(a,b):
    global s
    assert s.count(a)==1,a
    s=s.replace(a,b)
def section(t,start,end):
    a=t.index(start)
    return t[a:t.index(end,a)]
replace('#include "er20.h"', '''#include "er20.h"
static inline bool er22_original(unsigned gen, uint32_t id)
{
   return gen == 8 && (id == 0x44050a21 || id == 0x44050a31 || id == 0x44051431);
}''')
replace('   auto get_hash = [&](uint32_t *data, size_t size) {','''   const auto *physical = cmd->device->physical_device;
   const bool bucketed = physical->info->chip == 8 &&
      !er22_original(physical->info->chip, uint32_t(physical->dev_id.chip_id));
   auto get_hash = [&](uint32_t *data, size_t size) {''')
replace('if (cmd->device->physical_device->info->chip == 8)\n         *ptr++ = er19::bucket','if (bucketed)\n         *ptr++ = er19::bucket')
replace('(cmd->device->physical_device->info->chip == 8 ? 4 : 3)','(bucketed ? 4 : 3)')
replace('   history.first->second.profiled.initialize_prior(er19::prior(\n      gpu->info->chip, uint32_t(gpu->dev_id.chip_id), gpu->usable_gmem_size_gmem));','''   if (!er22_original(gpu->info->chip, uint32_t(gpu->dev_id.chip_id)))
      history.first->second.profiled.initialize_prior(er19::prior(
         gpu->info->chip, uint32_t(gpu->dev_id.chip_id), gpu->usable_gmem_size_gmem));''')
# The shared ER19 HDR helper widened just the dimension check.
classic=section(old,'      if (config.is_enabled(algorithm::PROFILED) && pass->attachment_count','      return std::nullopt;')
assert classic.count('er11_hdr_resume(')==1
classic=classic.replace('er11_hdr_resume(', 'framebuffer->width == 1280 && framebuffer->height == 720 &&\n          er11_hdr_resume(')
replace('   bool can_early_return = !config.test(mod_flag::PREEMPT_OPTIMIZE);','''   bool can_early_return = !config.test(mod_flag::PREEMPT_OPTIMIZE);
   const bool original = er22_original(device->physical_device->info->chip,
                                      uint32_t(device->physical_device->dev_id.chip_id));''')
key='      const auto *gpu = device->physical_device;\n      if (config.is_enabled(algorithm::PROFILED) && can_early_return &&'
replace(key,'      if (original) {\n'+''.join(('   '+l if l.strip() else l) for l in classic.splitlines(True))+'         return std::nullopt;\n      }\n'+key)
replace('       !cmd_state->per_layer_render_area && framebuffer->width >= 320 && framebuffer->height >= 180) {','''       (original ? ((framebuffer->width == 1280 && framebuffer->height == 720) ||
                    (framebuffer->width == 4096 && framebuffer->height == 4096)) :
                   (!cmd_state->per_layer_render_area && framebuffer->width >= 320 && framebuffer->height >= 180))) {''')
p.write_text(s)
p=vk/'tu_cmd_buffer.cc'
assert p.read_text().count('ER21 recorded SYSMEM=')==1
p.write_text(p.read_text().replace('ER21 recorded SYSMEM=', 'ER22 recorded SYSMEM='))
