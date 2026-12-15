/* SPDX-License-Identifier: MIT */
#ifndef TU_GEN78_R8_H
#define TU_GEN78_R8_H
#include <stddef.h>
#include <stdint.h>

enum class tu_r8_template_kind : uint8_t { generic, storage, plain };

/* Only single-element, ordinary descriptors qualify. Preserve the exact
 * order of entries, including repeated or overlapping destinations. */
template<class Entry, class Type>
static inline tu_r8_template_kind
tu_r8_classify(const Entry *entries, uint32_t count, Type storage,
               Type ubo, Type sampled, Type image, Type sampler)
{
   if (!count) return tu_r8_template_kind::generic;
   bool all_storage = true;
   for (uint32_t i = 0; i < count; ++i) {
      const auto &e = entries[i];
      const auto t = e.descriptor_type;
      if (e.descriptor_count != 1 || e.immutable_samplers ||
          e.copy_immutable_samplers ||
          (t != storage && t != ubo && t != sampled && t != image && t != sampler))
         return tu_r8_template_kind::generic;
      all_storage &= t == storage;
   }
   return all_storage ? tu_r8_template_kind::storage : tu_r8_template_kind::plain;
}

template<class Entry, class Encode>
static inline void
tu_r8_encode_single(const Entry *entries, uint32_t count, uint32_t *dst,
                    const void *data, Encode encode)
{
   const auto *bytes = static_cast<const char *>(data);
   for (uint32_t i = 0; i < count; ++i) {
      const auto &e = entries[i];
      encode(e.descriptor_type, dst + e.dst_offset, bytes + e.src_offset);
   }
}
#endif
