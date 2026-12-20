// SPDX-License-Identifier: MIT
#pragma once
#include <stdint.h>
namespace er19 {
inline bool unified(unsigned gen) { return gen == 7 || gen == 8; }
inline bool small8(uint32_t id) {
   switch (id) {
   case 0x44010000: case 0x44010200: case 0x44030000:
   case 0x44050000: case 0x44050001: case 0x44050100: return true;
   default: return false;
   }
}
inline bool large8(uint32_t id) {
   return id == 0x44050a31 || id == 0x44041430 || id == 0x44051431;
}
inline bool tested8(uint32_t id) {
   return small8(id) || large8(id) || id == 0x44050a21 ||
          id == 0x44030a00 || id == 0x44030a20;
}
// Prior for newly allocated histories only. Keep both alternatives measurable.
inline unsigned prior(unsigned gen, uint32_t id, uint32_t usable) {
   if (gen == 7) return usable && usable <= (3u<<20) ? 65 : 50;
   if (gen != 8 || !usable) return 50;
   if (small8(id)) return 80;
   if (large8(id) && usable >= (14u<<20)) return 30;
   return 50;
}
inline unsigned bucket(unsigned draws) {
   return draws <= 16 ? 0 : draws <= 40 ? 1 : draws <= 128 ? 2 : 3;
}
// Budget after the driver accounts for alignment, depth, CCU and VPC.
inline bool resume(unsigned gen, uint32_t id, unsigned draws, unsigned w,
                   unsigned h, unsigned pixels, unsigned count,
                   unsigned loads, unsigned stores, unsigned kept,
                   bool hdr, bool d16, bool clear) {
   if (!unified(gen) || clear || !w || !h || draws < 5 || draws > 40)
      return false;
   if (d16) return gen == 8 && count == 1 && w == 4096 && h == 4096 &&
                   loads == 1 && draws <= 24;
   if (w < 320 || h < 180 || w <= h || count < 2 || count > 6) return false;
   if (hdr) return draws <= 16;
   if (loads != count || !pixels) return false;
   if (count == 2) return stores && draws <= 12;
   if (kept < 3) return false;
   const bool tiled = uint64_t(w)*h > pixels;
   const unsigned limit = gen == 7 ? (tiled ? 16 : 8) :
                          small8(id) ? (tiled ? 40 : 24) :
                          (tiled ? 24 : 12);
   return draws <= limit;
}
}
