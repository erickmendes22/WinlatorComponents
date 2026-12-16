// SPDX-License-Identifier: MIT
#pragma once
#include <stdint.h>
#include <vulkan/vulkan_core.h>

// One run replaces several lookups in the generic descriptor template.
// Only metadata is retained. Each push still reads the caller's current data.
struct er8_run {
   uint16_t offset;
   uint8_t type;
   uint8_t count;
};

static inline unsigned
er8_stride(unsigned type)
{
   return type == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER ?
      sizeof(VkDescriptorBufferInfo) : sizeof(VkDescriptorImageInfo);
}

template<class Entry>
static inline unsigned
er8_collect(er8_run *runs, const Entry *entries, unsigned count)
{
   if (count > 64)
      return 0;
   unsigned n = 0;
   for (unsigned i = 0; i < count; ++i) {
      const auto &e = entries[i];
      const unsigned type = e.descriptor_type;
      if (e.src_offset > UINT16_MAX || e.dst_offset != 16 * i ||
          e.dst_stride != 16 || e.descriptor_count != 1 ||
          e.immutable_samplers || e.copy_immutable_samplers ||
          (type != VK_DESCRIPTOR_TYPE_STORAGE_BUFFER &&
           type != VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE &&
           type != VK_DESCRIPTOR_TYPE_STORAGE_IMAGE &&
           type != VK_DESCRIPTOR_TYPE_SAMPLER))
         return 0;
      if (n && runs[n-1].type == type &&
          e.src_offset == runs[n-1].offset + runs[n-1].count * er8_stride(type)) {
         ++runs[n-1].count;
      } else {
         runs[n++] = {uint16_t(e.src_offset), uint8_t(type), 1};
      }
   }
   return n;
}

// A run pays for a dispatch of its own. Do not replace the flat loop
// for alternating types or short templates without enough locality.
template<class Entry>
static inline unsigned
er8_plan(er8_run *runs, const Entry *entries, unsigned count)
{
   if (count < 8)
      return 0;
   const unsigned n = er8_collect(runs, entries, count);
   return n * 3 <= count ? n : 0;
}

template<class Encode>
static inline void
er8_encode(const er8_run *runs, unsigned count, uint32_t *dst,
           const void *data, Encode encode)
{
   for (unsigned i = 0; i < count; ++i) {
      const er8_run r = runs[i];
      const char *src = static_cast<const char *>(data) + r.offset;
      // Keep the switch outside the loop and the original descriptor order.
      auto emit = [&](auto type) {
         for (unsigned j = 0; j < r.count; ++j) {
            encode(type, dst, src + j * er8_stride(type));
            dst += 16;
         }
      };
      switch (r.type) {
      case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER: emit(VK_DESCRIPTOR_TYPE_STORAGE_BUFFER); break;
      case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE: emit(VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE); break;
      case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE: emit(VK_DESCRIPTOR_TYPE_STORAGE_IMAGE); break;
      case VK_DESCRIPTOR_TYPE_SAMPLER: emit(VK_DESCRIPTOR_TYPE_SAMPLER); break;
      }
   }
}

// A full draw always establishes the group, including after a state reset.
static inline bool
er8_emit_load(bool a8xx, bool dirty, bool empty, bool &disabled)
{
   if (!dirty)
      return false;
   const bool emit = !a8xx || !empty || !disabled;
   disabled = empty;
   return emit;
}

// Gather a WAIT_ALL only when every fence is already a timestamp on the
// same KGSL timeline. Reject ambiguous ordering across the half-range.
template<class Get, class State>
static inline bool
er8_latest(unsigned count, Get get, State ts, uint32_t &latest)
{
   if (count < 2)
      return false;
   const auto *first = get(0);
   if (first->state != ts || !first->queue)
      return false;
   int64_t lo = 0, hi = 0;
   for (unsigned i = 1; i < count; ++i) {
      const auto *s = get(i);
      if (s->state != ts || s->queue != first->queue ||
          s->context_id != first->context_id)
         return false;
      const int64_t delta = int32_t(s->timestamp - first->timestamp);
      if (delta > hi) hi = delta;
      if (delta < lo) lo = delta;
   }
   if (hi - lo >= (int64_t(1) << 31))
      return false;
   latest = first->timestamp + uint32_t(hi);
   return true;
}
