/* SPDX-License-Identifier: MIT */
#ifndef TU_A7XX_CACHE_H
#define TU_A7XX_CACHE_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>

/* Immutable allocations in a single command-buffer recording only. The caller
 * clears every entry before releasing sub_cs BOs. Never caches GPU-written data.
 * Keys are exact byte spans; hashes only select an entry, never certify a hit. */
template <size_t A, size_t B>
struct tu_a7xx_cache_entry {
   uint64_t identity, tag, iova;
   uint32_t a_size, b_size, value_size;
   uint8_t a[A], b[B];

   bool matches(uint64_t id, uint64_t t, const void *ap, size_t an,
                const void *bp, size_t bn) const
   {
      return iova && identity == id && tag == t &&
             an <= A && bn <= B && a_size == an && b_size == bn &&
             (!an || memcmp(a, ap, an) == 0) &&
             (!bn || memcmp(b, bp, bn) == 0);
   }

   void store(uint64_t id, uint64_t t, const void *ap, size_t an,
              const void *bp, size_t bn, uint64_t addr, uint32_t size)
   {
      if (!addr || !size || an > A || bn > B)
         return;
      identity = id;
      tag = t;
      a_size = an;
      b_size = bn;
      if (an) memcpy(a, ap, an);
      if (bn) memcpy(b, bp, bn);
      value_size = size;
      iova = addr;
   }
};
#endif
