/* SPDX-License-Identifier: MIT */
#ifndef TU_GEN78_R6_H
#define TU_GEN78_R6_H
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
/* Gen8 half-wave emulation and forced concurrent binning keep the original
 * rebind path. Gen7 eligibility is unchanged. */
static constexpr bool tu_gen78_rebind_allowed(unsigned gen, bool half_wave,
                                              bool force_cb)
{
   return gen == 7 || (gen == 8 && !half_wave && !force_cb);
}
struct tu_a7xx_r5_stats {
   uint64_t binds, skipped, ib_dwords;
};
#endif
