// SPDX-License-Identifier: MIT
#pragma once
#include <stdint.h>
#include <stdio.h>
namespace er20 {
constexpr bool target(uint32_t id)
{
   return id == 0x44050000 || id == 0x44050001 || id == 0x44050100;
}
constexpr unsigned group(unsigned colors, bool depth)
{
   return !colors && depth ? 0 : colors >= 3 ? 1 : 2;
}
// Avoid periodic aliasing with the same draw position in each frame.
struct Sampler {
   uint32_t state = 0x39b145afu;
   bool take() {
      state ^= state << 13;
      state ^= state >> 17;
      state ^= state << 5;
      return (state & 31u) == 0;
   }
};
struct Stats {
   struct Cell { unsigned passes, draws; uint64_t ticks; };
   Cell cell[2][3]{};
   unsigned total = 0;
   bool add(bool sys, unsigned kind, unsigned draws, uint64_t ticks, unsigned limit) {
      auto &v = cell[sys ? 0 : 1][kind];
      ++v.passes;
      v.draws += draws;
      v.ticks += ticks;
      return ++total == limit;
   }
   void flush(bool timed) {
      for (unsigned i = 0; i < 2; ++i) {
         const auto *c = cell[i];
         if (!(c[0].passes + c[1].passes + c[2].passes)) continue;
         fprintf(stderr, "ER20 %s %s depth=%u/%u/%llu mrt=%u/%u/%llu other=%u/%u/%llu\n",
                 timed ? "samples/passes-draws-us" : "recorded/passes-draws-zero",
                 i ? "GMEM" : "SYSMEM",
                 c[0].passes, c[0].draws, c[0].ticks * 5ull / 96,
                 c[1].passes, c[1].draws, c[1].ticks * 5ull / 96,
                 c[2].passes, c[2].draws, c[2].ticks * 5ull / 96);
      }
      *this = {};
   }
};
}
