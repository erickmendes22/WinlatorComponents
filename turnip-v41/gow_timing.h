// SPDX-License-Identifier: MIT
#pragma once
#include <stdint.h>
namespace gow_timing {
static inline bool duration(uint64_t begin,uint64_t end,uint64_t bin_begin,
                            uint64_t bin_end, uint64_t &out) {
   if (!begin || end < begin || (bin_begin==0)!=(bin_end==0) || bin_end<bin_begin)
      return false;
   const uint64_t draw=end-begin,bin=bin_end-bin_begin;
   if (bin>UINT64_MAX-draw) return false;
   out=draw+bin;
   return true;
}
}
