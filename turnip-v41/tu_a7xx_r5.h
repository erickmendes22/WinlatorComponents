/* SPDX-License-Identifier: MIT */
#ifndef TU_A7XX_R5_H
#define TU_A7XX_R5_H
#include <stdint.h>

/* A cursor is valid only in the same recording. Every change to the
 * recorded main stream, including appended entries, invalidates it. */
struct tu_a7xx_cursor {
   const void *cur, *start, *end;
   uint32_t entries, ro, rw;
   bool same(const tu_a7xx_cursor &b) const {
      return cur && cur == b.cur && start == b.start && end == b.end &&
             entries == b.entries && ro == b.ro && rw == b.rw;
   }
};
struct tu_a7xx_bind_key {
   tu_a7xx_cursor cursor;
   const void *shader;
   uint64_t shader_iova, load_iova;
   uint32_t shader_size, load_size;
   bool valid;
   bool same(const tu_a7xx_bind_key &b) const {
      return valid && b.valid && shader == b.shader &&
             shader_iova == b.shader_iova && shader_size == b.shader_size &&
             load_iova == b.load_iova && load_size == b.load_size &&
             cursor.same(b.cursor);
   }
};
struct tu_a7xx_push_key {
   static constexpr unsigned limit = 8;
   const void *layout;
   uint32_t set, count;
   uint64_t iova;
   uint64_t addr[limit];
   uint32_t range[limit];
   bool same(const tu_a7xx_push_key &b) const {
      if (!iova || !layout || layout != b.layout || set != b.set ||
          !count || count > limit || count != b.count)
         return false;
      for (unsigned i = 0; i < count; ++i)
         if (addr[i] != b.addr[i] || range[i] != b.range[i])
            return false;
      return true;
   }
};
struct tu_a7xx_r5_stats {
   uint64_t binds, skipped, ib_dwords, push_candidates, push_hits, push_bytes;
};
#endif
