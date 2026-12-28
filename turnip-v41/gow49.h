// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
#include <cstdlib>

namespace gow49 {
// Dynamic rendering reserves a resolve slot per color. An unused slot is
// not an operation. Reject missing arrays and any actual resolve target.
template<class Attachment>
inline bool unused_slots(const Attachment* slots, unsigned count) {
   if (count && !slots) return false;
   for (unsigned i=0;i<count;++i)
      if (slots[i].attachment != UINT32_MAX) return false;
   return true;
}
// Keep the original 720p policy available independently of the companion
// profile. Only opt the game's internal MRT5 surface into the same training.
inline bool reduced131(unsigned w, unsigned h) {
   return (w == 960 && h == 540) || (w == 854 && h == 480) ||
          (w == 754 && h == 424) || (w == 640 && h == 360);
}
inline bool game128() {
   const char *profile = std::getenv("GOW2018_HDR_PIPELINE");
   return profile && profile[0] == '1' && profile[1] == 0;
}
inline bool enabled128() {
   static const bool on = game128() && !std::getenv("GOW128_NO_MRT540");
   return on;
}
inline bool sparse128() {
   static const bool on = game128() && !std::getenv("GOW128_NO_SPARSE_PROBES");
   return on;
}
// A target with one depth attachment or five colors and one depth attachment.
// Keep short passes on the original path. Do not alter explicit driver policy.
inline unsigned family(unsigned gen, unsigned width, unsigned height, unsigned layers,
                       unsigned colors, unsigned count, unsigned draws) {
   if (gen != 8 || layers != 1 || draws < 5) return 0;
   if (width != 1280 || height != 720) {
      if (!reduced131(width, height) || colors != 5 || count != 6 || !enabled128())
         return 0;
   }
   if (colors == 5 && count == 6) return 5;
   if (!colors && count == 1) return 1;
   return 0;
}
// Preserve exploration and the driver's lock rules. Only accelerate convergence
// when two independently measured running averages differ by at least 12.5%.
inline unsigned probability(unsigned current, uint64_t sys, uint64_t tile,
                            uint64_t ns, uint64_t nt) {
   if (!sys || !tile || ns < 8 || nt < 8 || current == 0 || current >= 100)
      return current;
   if (sys > tile && sys - tile > tile / 8 && current > 5) return 5;
   if (tile > sys && tile - sys > sys / 8 && current < 95) return 95;
   return current;
}
// Retain exploration. Only reduce slow tile probes on measured MRT5 passes.
inline unsigned mrt54(unsigned family, unsigned current, uint64_t sys, uint64_t tile,
                      uint64_t ns, uint64_t nt) {
   if (family == 5 && current >= 95 && current < 99 && ns >= 8 && nt >= 8 &&
       sys && tile > sys && tile - sys > sys / 4)
      return 99;
   return current;
}
// Called only for unlocked, non-immediate profiled passes. R59D kept
// every fourth GMEM probe at 99%. Keep every eighth only for well sampled
// histories where GMEM still takes more than twice the SYSMEM time.
inline unsigned probe_divisor128(unsigned family, unsigned probability,
                                 uint64_t sys, uint64_t tile, uint64_t ns, uint64_t nt) {
   if (family != 5 || probability != 99 || ns < 8 || nt < 8 || !sys ||
       tile <= sys || tile - sys <= sys / 4) return 1;
   if (ns >= 16 && nt >= 16 && tile - sys > sys && sparse128()) return 8;
   return 4;
}
inline bool skip_probe128(unsigned probability, unsigned divisor, uint64_t roll,
                          unsigned scale) {
   return probability == 99 && divisor > 1 && (roll / scale) % divisor != 0;
}
// Only suppress an extra internal timer on the dominant path. Keep all
// alternate draws timed, including converted probes, and sample 1 in 16
// ordinary SYSMEM draws instead of 1 in 8 in strongly converged mode.
inline bool omit_extra128(unsigned probability, unsigned divisor, uint64_t roll,
                          unsigned scale) {
   return divisor == 8 && probability == 99 && roll % scale < probability &&
          (roll / scale) % 16 == 8;
}
// Keep preserved five-target passes in system memory to avoid reloading
// and writing back entire tile sets. No change to load/store semantics.
template<class Pass>
inline bool direct49(const Pass *p, unsigned family, unsigned draws) {
   if (family!=5 || draws<5 || draws>96 || p->attachment_count!=6) return false;
   for (unsigned i=0;i<5;i++) {
      const auto idx=p->subpasses[0].color_attachments[i].attachment;
      if (idx>=6) return false;
      const auto &a=p->attachments[idx];
      if (!a.load || !a.store || a.clear_mask || a.samples!=1) return false;
   }
   return true;
}
inline unsigned distance(unsigned fetch, unsigned lod, unsigned stores) {
   if (stores != 2) return 0;
   if (fetch == 10 && lod == 3) return 128;
   if ((fetch == 11 && (lod == 6 || lod == 9)) || (fetch == 14 && lod == 6))
      return 4;
   return 0;
}
}
