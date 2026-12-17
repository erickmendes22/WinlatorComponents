// SPDX-License-Identifier: MIT
#include "er11.h"
#include <cassert>
#include <cstdio>
#include <random>

static void paired_layouts()
{
   enum Type { ssbo, texture, image, sampler, unsupported };
   struct Entry {
      Type descriptor_type;
      unsigned descriptor_count, dst_offset, dst_stride;
      bool immutable_samplers, copy_immutable_samplers;
   };
   Entry entries[65]{};
   std::mt19937 gen(811);
   for (unsigned test=0;test<100000;test++) {
      unsigned n=1+gen()%64, words=0;
      for(unsigned i=0;i<n;i++) {
         Type type=i ? Type(gen()%4) : ssbo;
         unsigned stride=type==ssbo ? 32 : 16;
         entries[i]={type,1,words,stride,false,false};
         words+=stride;
      }
      auto eligible=[&](unsigned count,unsigned size){
         return er11_paired_layout(entries,count,size,ssbo,texture,image,sampler);
      };
      assert(eligible(n,words*4));
      assert(!eligible(65,words*4));
      assert(!eligible(n,words*4+64));
      auto &e=entries[gen()%n];
      switch (test%6) {
      case 0: ++e.dst_offset; break;
      case 1: e.descriptor_count=2; break;
      case 2: e.immutable_samplers=true; break;
      case 3: e.copy_immutable_samplers=true; break;
      case 4: e.dst_stride^=48; break;
      case 5: e.descriptor_type=unsupported; break;
      }
      assert(!eligible(n,words*4));
   }
   puts("PASS 100000 dual-view layouts and malformed variants");
}

int main()
{
   paired_layouts();
   std::mt19937 gen(0x11830);
   er11_params last = {};
   for (unsigned i = 0; i < 200000; ++i) {
      uint64_t va = (uint64_t(gen()) << 32) | gen();
      uint32_t base = gen(), inv = gen();
      uint32_t actual[130] = {}, ref[130] = {};
      er11_set0(actual, base, va, inv);
      ref[0] = base;
      memcpy(&ref[1], &va, sizeof(va));
      ref[3] = inv;
      ref[4] = 1;
      assert(!memcmp(ref, actual, sizeof(ref)));
      uint32_t words[128];
      for (auto &word : words)
         word = gen();
      unsigned n = 1 + gen() % 126;
      unsigned offset = gen() % (129 - n);
      er11_shared(actual, base, words + offset, n);
      for (unsigned j = 0; j < n; ++j)
         ref[1 + j] = words[offset + j];
      assert(!memcmp(ref, actual, sizeof(ref)));
      n = 1 + gen() % 16;
      er11_remember(last, words, n, va);
      assert(er11_match(last, words, n) && last.iova == va);
      assert(!er11_match(last, words, n - 1));
      assert(!er11_match(last, words, n + 1));
      words[gen() % n] ^= 1u << (gen() % 32);
      assert(!er11_match(last, words, n));
      last = {};
      assert(!er11_match(last, words, n));
   }
   puts("PASS 200000 randomized set0 packets, shared payloads and exact CS upload reuse/reset cases");
}
