/* SPDX-License-Identifier: MIT */
#include "freedreno_layout.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <initializer_list>

static uint32_t rnd(uint32_t &s)
{
   s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s;
}

template <chip CHIP>
static unsigned check()
{
   const uint8_t swiz[4] = {PIPE_SWIZZLE_X, PIPE_SWIZZLE_Y,
                             PIPE_SWIZZLE_Z, PIPE_SWIZZLE_W};
   const enum pipe_format formats[] = {PIPE_FORMAT_R8_UINT, PIPE_FORMAT_R16_UINT,
                                        PIPE_FORMAT_R32_UINT, PIPE_FORMAT_R32G32_UINT};
   const uint32_t sizes[] = {0,1,2,3,4,15,16,17,63,64,65,32767,32768,32769,
                              65535,65536,131071,131072,1u<<24,1u<<27};
   uint32_t s = 0x734a92b1;
   unsigned count = 0;
   for (auto format : formats) {
      unsigned elem = util_format_get_blocksize(format);
      for (auto mode : {FDL_SSBO_EMULATION_DISABLED, FDL_SSBO_EMULATION_ENABLED}) {
         for (unsigned i = 0; i < 20000; ++i) {
            uint64_t va = ((uint64_t(rnd(s) & 0x3ff) << 32) | rnd(s)) & ~(uint64_t(elem) - 1);
            if (i < 64) va = (i * elem) & 63;
            uint32_t size = i < sizeof(sizes)/sizeof(sizes[0]) ? sizes[i] : rnd(s) & ((1u<<27)-1);
            uint32_t a[FDL6_TEX_CONST_DWORDS], b[FDL6_TEX_CONST_DWORDS];
            memset(a, 0xa5, sizeof(a)); memset(b, 0x5a, sizeof(b));
            fdl6_buffer_view_init<CHIP>(a, format, swiz, va, size, 1, mode);
            fdl6_ssbo_view_init<CHIP>(b, format, va, size, mode);
            if (memcmp(a,b,sizeof(a))) {
               fprintf(stderr,"SSBO mismatch gen %u format %u addr %llx size %u mode %u\n",
                       unsigned(CHIP), unsigned(format), (unsigned long long)va, size, unsigned(mode));
               abort();
            }
            ++count;
         }
      }
   }
   printf("Gen %u: %u full descriptor equality checks passed\n", unsigned(CHIP), count);
   return count;
}
int main()
{
   unsigned count = check<A6XX>() + check<A7XX>() + check<A8XX>();
   printf("%u descriptor comparisons passed\n", count);
}
