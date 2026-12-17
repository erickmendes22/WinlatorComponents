// SPDX-License-Identifier: MIT
#pragma once
#include <stdint.h>

// Same allocation and reservation as tu_cs_alloc, specialized for the two
// common alignments. Leave the CS untouched if the generic path is needed.
template<unsigned Align, class CS, class Memory>
static inline bool
er15_try_alloc(CS *cs, uint32_t count, Memory *mem)
{
   static_assert(Align == 1 || Align == 16);
   if (!count || cs->mode != TU_CS_MODE_SUB_STREAM || cs->status != VK_SUCCESS ||
       !cs->cur || cs->start != cs->cur || count > (UINT32_MAX - Align + 1) / Align)
      return false;
   uint32_t required = count * Align + (Align - 1);
   if (uint32_t(cs->end - cs->cur) < required)
      return false;
   auto *bo = cs->refcount_bo;
   if (!bo) {
      const auto &list = cs->writeable ? cs->read_write : cs->read_only;
      if (!list.bo_count)
         return false;
      bo = list.bos[list.bo_count - 1];
   }
   auto *base = static_cast<uint32_t *>(bo->map);
   uint32_t off = uint32_t(cs->cur - base);
   off = (off + Align - 1) & ~(Align - 1);
   cs->reserved_end = cs->cur + required;
   mem->map = base + off;
   mem->iova = bo->iova + uint64_t(off) * sizeof(uint32_t);
   mem->writeable = cs->writeable;
   cs->start = cs->cur = base + off + count * Align;
   return true;
}
