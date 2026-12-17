// SPDX-License-Identifier: MIT
#pragma once
#include <stdint.h>

// Single queue, first KGSL context only. Zero means no proof. UINT32_MAX
// disables use for the rest of this queue's lifetime. Only successful
// RETIRED reads can provide proof. No negative caching or inferred progress.
static inline bool
er15_proven(uint32_t *slot, uint32_t stamp)
{
   uint32_t done = __atomic_load_n(slot, __ATOMIC_ACQUIRE);
   return stamp && done != UINT32_MAX && stamp <= done;
}

static inline void
er15_disable(uint32_t *slot)
{
   __atomic_store_n(slot, UINT32_MAX, __ATOMIC_RELEASE);
}

// Called under submit_mutex before signal publication. Stop well before
// wrap and on any discontinuity. A delayed reader cannot undo disable.
static inline void
er15_submitted(uint32_t *slot, int previous, uint32_t stamp)
{
   if (!stamp || stamp > INT32_MAX || (previous != -1 && stamp <= uint32_t(previous)))
      er15_disable(slot);
}

static inline void
er15_confirm(uint32_t *slot, int submitted, uint32_t retired)
{
   if (submitted <= 0 || !retired || retired > uint32_t(submitted))
      return;
   uint32_t old = __atomic_load_n(slot, __ATOMIC_RELAXED);
   if (old < retired)
      (void)__atomic_compare_exchange_n(slot, &old, retired, false,
                                        __ATOMIC_RELEASE, __ATOMIC_RELAXED);
}
