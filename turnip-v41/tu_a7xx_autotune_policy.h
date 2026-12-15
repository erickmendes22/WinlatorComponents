/* SPDX-License-Identifier: MIT */
#ifndef TU_A7XX_AUTOTUNE_POLICY_H
#define TU_A7XX_AUTOTUNE_POLICY_H
#include <cstdint>

/* 0 = no confident preference; 1 = sysmem; 2 = gmem.
 * Only valid positive timings <= one second are passed by the caller.
 * Require 15% faster to establish or reverse a preference; retain the
 * prior direction within a 5% hysteresis band, otherwise use the model. */
static inline uint32_t
tu_a7xx_preference(uint64_t nsamples, uint64_t ngsamples,
                   uint64_t sys, uint64_t gmem, uint32_t previous)
{
   if (nsamples < 4 || ngsamples < 4 || !sys || !gmem ||
       sys > 19200000 || gmem > 19200000)
      return 0;
   if (sys * 100 <= gmem * 85)
      return 1;
   if (gmem * 100 <= sys * 85)
      return 2;
   if (previous == 1 && sys * 100 <= gmem * 95)
      return 1;
   if (previous == 2 && gmem * 100 <= sys * 95)
      return 2;
   return 0;
}

/* Explore the alternative sparsely. Initially 1/8, once a stable winner
 * has been measured 1/64. Counter is per render-pass history. */
static inline bool
tu_a7xx_choose_sysmem(bool prior_sysmem, uint32_t preference, uint32_t count)
{
   const bool best = preference == 1 || (preference == 0 && prior_sysmem);
   const uint32_t mask = preference ? 63u : 7u;
   return ((count & mask) == mask) ? !best : best;
}
#endif
