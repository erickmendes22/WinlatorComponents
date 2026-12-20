// SPDX-License-Identifier: MIT
#pragma once
#include <stdint.h>
#include <string.h>

// Command-buffer-local copy of a shared graphics constants packet.
// Keep the mapped command stream write-only. Never reuse a descriptor set.
struct gow46_packet {
   uint64_t iova;
   uint32_t header, count, payload[32];
   bool writeable;
};

static inline bool
gow46_equal(const gow46_packet &p, uint32_t header, const uint32_t *words, unsigned n)
{
   return n && n <= 32 && p.count == n && p.iova && p.header == header &&
          p.payload[0] == words[0] && !memcmp(p.payload, words, n * sizeof(*words));
}

static inline void
gow46_store(gow46_packet &p, uint32_t header, const uint32_t *words, unsigned n,
            uint64_t iova, bool writeable)
{
   if (!n || n > 32) return;
   memcpy(p.payload, words, n * sizeof(*words));
   p.header = header;
   p.count = n;
   p.iova = iova;
   p.writeable = writeable;
}
