// SPDX-License-Identifier: MIT
#pragma once

#include <array>
#ifdef ER16_PROFILE
#include <cstdio>
#endif
#include <cstdint>

// Exact value cache. No device/render-pass pointers, shared state, or allocations.
// The table is owned by the recording thread; collisions only cause recomputation.
namespace er16 {
struct TileKey {
   uint32_t width, height, full_pixels, avoid_pixels, align_w, align_h,
            max_w, max_h, pipes;
   bool operator==(const TileKey &other) const {
      return width == other.width && height == other.height &&
             full_pixels == other.full_pixels && avoid_pixels == other.avoid_pixels &&
             align_w == other.align_w && align_h == other.align_h &&
             max_w == other.max_w && max_h == other.max_h && pipes == other.pipes;
   }
   unsigned index() const {
      uint32_t h = (width * 0x9e3779b1u) ^ (height * 0x85ebca77u) ^
                   (full_pixels * 0xc2b2ae3du) ^ (avoid_pixels * 0x27d4eb2fu);
      return (h ^ (h >> 11) ^ (h >> 22)) & 31;
   }
};

template<class T, unsigned N>
struct TileCache {
   struct Entry {
      TileKey key{};
      bool valid{};
      std::array<T, N> layouts{};
   };
   Entry slots[32]{};

   bool get(const TileKey &key, T *out) const {
      const auto &e = slots[key.index()];
      const bool hit = e.valid && e.key == key;
#ifdef ER16_PROFILE
      static thread_local unsigned probes, hits;
      hits += unsigned(hit);
      if (++probes == 65536) {
         std::fprintf(stderr, "ER16 profile tiles=%u hits=%u misses=%u\n", probes, hits, probes-hits);
         probes = hits = 0;
      }
#endif
      if (!hit)
         return false;
      for (unsigned i = 0; i < N; ++i)
         out[i] = e.layouts[i];
      return true;
   }

   void put(const TileKey &key, const T *out) {
      auto &e = slots[key.index()];
      e.key = key;
      for (unsigned i = 0; i < N; ++i)
         e.layouts[i] = out[i];
      e.valid = true;
   }
};
} // namespace er16
