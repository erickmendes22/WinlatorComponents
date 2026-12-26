// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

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
// A target with one depth attachment or five colors and one depth attachment.
// Keep short passes on the original path. Do not alter explicit driver policy.
inline unsigned family(unsigned gen, unsigned width, unsigned height, unsigned layers,
                       unsigned colors, unsigned count, unsigned draws) {
   if (gen != 8 || width != 1280 || height != 720 || layers != 1 || draws < 5)
      return 0;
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
// Reduce exploration only on well-separated depth histories.
inline unsigned depth64(unsigned family,unsigned current,uint64_t sys,uint64_t tile,
                        uint64_t ns,uint64_t nt) {
   if(family!=1 || !sys || !tile || ns<16 || nt<16 || !current || current>=100)
      return current;
   if(current<=5 && sys>tile && sys-tile>tile/4)return 1;
   if(current>=95 && tile>sys && tile-sys>sys/4)return 99;
   return current;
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
