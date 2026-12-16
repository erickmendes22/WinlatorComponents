// SPDX-License-Identifier: MIT
#pragma once
#include <stdint.h>

// Compare only hardware-visible fields, including null and partial binds.
template<class Binding>
static inline bool er_set_vb(Binding& binding, uint64_t base, uint32_t size)
{
   if (binding.base == base && binding.size == size)
      return false;
   binding.base = base;
   binding.size = size;
   return true;
}
static inline bool er_single_ssbo(bool s16, bool isam, bool s8)
{
   return s16 && isam && !s8;
}

static inline bool er_batch_sets(unsigned gen, bool full, bool samples, bool topology,
                                 bool lines, bool tess)
{
   return (gen == 7 || gen == 8) && !full && !samples && !topology && !lines && !tess;
}
