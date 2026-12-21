# SPDX-License-Identifier: MIT
from pathlib import Path
import shutil
vk = Path("src/freedreno/vulkan")
shutil.copyfile(Path(__file__).with_name("er20.h"),vk/"er20.h")
def edit(name, old, new):
    p = vk/name
    data = p.read_text()
    if data.count(old) != 1:
        raise ValueError((name,old,data.count(old)))
    p.write_text(data.replace(old,new))

p = "tu_autotune.cc"
edit(p,'#include "er19.h"','#include "er19.h"\n#include "er20.h"')
edit(p,'   bool sysmem;\n   uint32_t tile_count;', '''   bool sysmem;
   uint8_t er20_kind = 2;
   bool er20_sample = false;
   uint32_t tile_count;''')
# Preserve all mandatory paths, manual overrides, and latency-sensitive decisions.
anchor = "      if (config.is_enabled(algorithm::PROFILED) && can_early_return &&\n          er19::unified(gpu->info->chip)"
edit(p,anchor,'''      if (er20::target(uint32_t(gpu->dev_id.chip_id)) &&
          config.is_enabled(algorithm::PROFILED)) {
         static const bool explicit_algo = [] {
            const char *s = os_get_option("TU_AUTOTUNE_ALGO");
            return s && *s;
         }();
         if (!explicit_algo) {
            early_return_reason = "ER20 A830/A831 SYSMEM";
            return render_mode::SYSMEM;
         }
      }
'''+anchor)
anchor = "      if (entry_config.test(metric_flag::TS)) {\n         if (entry.sysmem) {"
edit(p,anchor,'''      if (entry_config.test(metric_flag::TS)) {
         const uint64_t duration = entry.get_rp_duration();
         static thread_local er20::Stats timings;
         if (timings.add(entry.sysmem, entry.er20_kind, entry.draw_count, duration, 256))
            timings.flush(true);
         if (entry.er20_sample)
            return; // Observations must never train the adaptive history.
         if (entry.sysmem) {''')
edit(p,'            uint64_t rp_duration = entry.get_rp_duration();\n\n            sysmem_rp_average.add(rp_duration);','            sysmem_rp_average.add(duration);')
edit(p,'gmem_rp_average.add(entry.get_rp_duration());','gmem_rp_average.add(duration);')
anchor='tu_autotune::render_mode\ntu_autotune::get_optimal_mode('
edit(p,anchor,'''void
tu_autotune::observe_er20(struct tu_cmd_buffer *cmd, rp_ctx_t *ctx, bool sysmem)
{
   const auto &state = cmd->state;
   const auto *pass = state.pass;
   const auto &sub = pass->subpasses[0];
   const unsigned kind = pass->subpass_count == 1 ?
      er20::group(sub.color_count, sub.depth_stencil_attachment.attachment != VK_ATTACHMENT_UNUSED) : 2;
   static thread_local er20::Stats recorded;
   if (recorded.add(sysmem, kind, state.rp.drawcall_count, 0, 8192))
      recorded.flush(false);
   if (*ctx) {
      (*ctx)->er20_kind = kind;
      return;
   }
   // The forced mode normally has no timer. Sample only eligible buffers,
   // with the same asynchronous lifetime and completion fence as Mesa.
   if (!er20::target(uint32_t(device->physical_device->dev_id.chip_id)) ||
       !enabled || (cmd->usage_flags & VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT) ||
       !state.rp.drawcall_count || state.per_layer_render_area || !state.attachments ||
       !pass->attachment_count || pass->subpass_count != 1 || pass->has_fdm || pass->has_msrtss)
      return;
   static thread_local er20::Sampler sampler;
   if (!sampler.take())
      return;
   const config_t config = active_config.load();
   if (!config.is_enabled(algorithm::PROFILED) || !config.test(metric_flag::TS) ||
       config.test(mod_flag::PREEMPT_OPTIMIZE))
      return;
   for (unsigned i = 0; i < pass->attachment_count; ++i)
      if (!state.attachments[i])
         return;
   rp_key key(pass, state.framebuffer, cmd);
   auto handle = find_or_create_rp_history(key);
   *ctx = cmd->autotune_ctx.attach_rp_entry(device, std::move(handle), config, state.rp.drawcall_count);
   if (*ctx) {
      (*ctx)->er20_kind = kind;
      (*ctx)->er20_sample = true;
   }
}

'''+anchor)
anchor='   render_mode get_optimal_mode(struct tu_cmd_buffer *cmd_buffer, rp_ctx_t *rp_ctx, rp_key_opt key_opt);'
edit('tu_autotune.h',anchor,anchor+'\n   void observe_er20(struct tu_cmd_buffer *cmd, rp_ctx_t *ctx, bool sysmem);')
edit('tu_cmd_buffer.cc','   if (use_sysmem_rendering(cmd_buffer, &rp_ctx, rp_key))','''   const bool er20_sys = use_sysmem_rendering(cmd_buffer, &rp_ctx, rp_key);
   if constexpr (CHIP == A7XX || CHIP == A8XX)
      cmd_buffer->device->autotune->observe_er20(cmd_buffer, &rp_ctx, er20_sys);
   if (er20_sys)''')

# Reuse the existing vertex cache-key bit without changing Gen1 fragment exports.
p = "tu_pipeline.cc"
edit(p,'#include "er19.h"','#include "er19.h"\n#include "er20.h"')
edit(p, "         fs.er11_sat_exports = fixed_exports && !er19::small8(chip_id) &&",
        "         const bool er20_three = fixed_exports &&")
edit(p, "         fs.force_sample_interp = false;\n         const unsigned n = g.rp->color_attachment_count;",
        """         fs.er11_sat_exports = er20_three && !er19::small8(chip_id);
         fs.force_sample_interp = false;
         const unsigned n = g.rp->color_attachment_count;""")
edit(p, "            (fs.er11_sat_exports || fs.er11_shadow_opt) &&",
        """            (fs.er11_sat_exports || fs.er11_shadow_opt ||
             (er20_three && er20::target(chip_id))) &&""")
