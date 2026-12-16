// SPDX-License-Identifier: MIT
#include "er8.h"
#include <cassert>
#include <cstdio>
#include <random>
struct Entry {
   VkDescriptorType descriptor_type;
   size_t src_offset;
   unsigned dst_offset, dst_stride = 16, descriptor_count = 1;
   bool immutable_samplers = false, copy_immutable_samplers = false;
};

int main()
{
   std::mt19937 rng(822);
   er8_run plan[64];
   Entry e[65]{};
   const VkDescriptorType types[] = { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
      VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
      VK_DESCRIPTOR_TYPE_SAMPLER };
   char data[65536 + 64]{};
   uint32_t words[64 * 16]{};
   unsigned checked = 0;
   for (unsigned round = 0; round < 20000; ++round) {
      unsigned n = 1 + rng()%64;
      size_t offset = 0;
      for (unsigned i = 0; i < n; ++i) {
         const auto type = i && rng()%2 ? e[i-1].descriptor_type : types[rng()%4];
         if (rng()%7 == 0) offset = rng()%1024;
         e[i] = {type, offset, 16*i};
         offset += er8_stride(type);
      }
      unsigned runs = er8_collect(plan, e, n);
      assert(er8_plan(plan,e,n) == (n >= 8 && 3*runs <= n ? runs : 0));
      assert(runs && runs <= n);
      unsigned pos = 0;
      er8_encode(plan, runs, words, data,
         [&](VkDescriptorType type, uint32_t *dst, const void *src) {
            assert(pos < n && type == e[pos].descriptor_type);
            assert(dst == words + e[pos].dst_offset);
            assert(src == data + e[pos].src_offset);
            ++pos;
         });
      assert(pos == n);
      checked += pos;
   }
   for (unsigned i = 0; i < 64; ++i)
      e[i] = {types[0], i*sizeof(VkDescriptorBufferInfo), i*16};
   assert(er8_plan(plan,e,64)==1 && plan[0].count==64);
   assert(!er8_plan(plan,e,65) && !er8_plan(plan,e,0));
   for (unsigned k = 0; k < 7; ++k) {
      auto backup = e[32];
      switch(k) {
      case 0: ++e[32].dst_offset; break;
      case 1: --e[32].dst_stride; break;
      case 2: e[32].immutable_samplers = true; break;
      case 3: e[32].copy_immutable_samplers = true; break;
      case 4: ++e[32].descriptor_count; break;
      case 5: e[32].descriptor_type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; break;
      case 6: e[32].src_offset = 65536; break;
      }
      assert(!er8_plan(plan,e,64));
      e[32] = backup;
   }
   assert(!er8_plan(plan,e,7));
   for (unsigned i = 0; i < 64; ++i)
      e[i].descriptor_type = types[i%2];
   assert(!er8_plan(plan,e,64));
   for (unsigned i = 0; i < 64; ++i)
      e[i].descriptor_type = types[i/16];
   assert(er8_plan(plan,e,64) == 4);
   bool disabled = false;
   assert(er8_emit_load(true,true,true,disabled));
   assert(!er8_emit_load(true,true,true,disabled));
   assert(!er8_emit_load(true,false,false,disabled) && disabled);
   assert(er8_emit_load(true,true,false,disabled) && !disabled);
   assert(er8_emit_load(true,true,true,disabled));
   assert(er8_emit_load(false,true,true,disabled));
   struct Sync { unsigned state, queue, context_id; uint32_t timestamp; };
   Sync sync[8]{};
   auto get = [&](unsigned i) { return &sync[i]; };
   uint32_t latest = 0;
   assert(!er8_latest(0,get,1u,latest) && !er8_latest(1,get,1u,latest));
   for (unsigned i = 0; i < 50000; ++i) {
      uint32_t base = i%2 ? 0xfffffff0u : uint32_t(rng());
      uint32_t high = 0;
      for (auto &s : sync) {
         uint32_t d = rng()%8192;
         s = {1,1,2,base+d};
         if (d > high) high = d;
      }
      assert(er8_latest(8,get,1u,latest) && latest == base+high);
   }
   sync[1].state = 0; assert(!er8_latest(8,get,1u,latest));
   sync[1].state = 1; sync[2].queue = 2; assert(!er8_latest(8,get,1u,latest));
   sync[2].queue = 1; sync[3].context_id++; assert(!er8_latest(8,get,1u,latest));
   sync[1].timestamp = sync[0].timestamp + 0x80000000u;
   assert(!er8_latest(2,get,1u,latest));
   printf("ER8 passed: %u descriptor operations, empty group transitions, 50000 timestamp sets and fallback guards\n",checked);
}
