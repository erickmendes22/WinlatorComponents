// SPDX-License-Identifier: MIT
#pragma once
#include <stdint.h>
#include <string.h>
// Accept only templates proven to overwrite each 64-byte slot in order.
template<class T>
inline bool er_full_push(const T *t, uint32_t bytes, bool single_ssbo) {
   if (!bytes || bytes%64 || t->entry_count!=bytes/64 || t->entry_count>64)
      return false;
   for (uint32_t i=0;i<t->entry_count;++i) {
      const auto &e=t->entry[i];
      if(e.descriptor_count!=1 || e.dst_offset!=16*i || e.dst_stride!=16 ||
         e.immutable_samplers) return false;
      switch(e.descriptor_type) {
      case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:
         if(!single_ssbo) return false;
         break;
      case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:
      case VK_DESCRIPTOR_TYPE_STORAGE_IMAGE:
      case VK_DESCRIPTOR_TYPE_SAMPLER: break;
      default: return false;
      }
   }
   return true;
}
// New pushes never change the storage of an already recorded command.
inline void er_seed_push(void *dst, const void *previous, uint32_t old_bytes,
                         uint32_t bytes, bool full) {
   if(full || !bytes) return;
   const uint32_t keep=previous?(old_bytes<bytes?old_bytes:bytes):0;
   if(keep) memcpy(dst,previous,keep);
   if(keep<bytes) memset(static_cast<unsigned char*>(dst)+keep,0,bytes-keep);
}
