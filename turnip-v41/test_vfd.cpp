// SPDX-License-Identifier: MIT
#include "er11.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <random>
#include <cstring>

struct Binding { uint64_t base; uint32_t size; };
static uint32_t hdr(unsigned i)
{
   const unsigned reg = 0xa010 + i*4;
   return 0x40000083u | (reg << 8) | (unsigned(!__builtin_parity(reg)) << 27);
}

static void exercise(unsigned mode)
{
   std::mt19937 gen(83214 + mode);
   Binding current[32] = {};
   er11_vfd_state state = {};
   unsigned bound = 0, baseline = 0, packed = 0;
   uint32_t packet[130] = {};
   for (unsigned draw = 0; draw < 100000; draw++) {
      if (!(draw % 149)) {
         bound = 0;
         state = {};
         memset(current, 0, sizeof(current));
      }
      const bool fuzz = mode == 0;
      const unsigned n = fuzz ? gen() % 33 : mode == 1 ? 6 : draw % 2 ? 4 : 8;
      const uint32_t valid = fuzz ? gen() : (1u << n) - 1;
      const bool known = !fuzz || (gen()%16 != 0);
      const unsigned calls = fuzz ? gen()%4 : mode==3 ? 2 : 1;
      for (unsigned j=0; j<calls; j++) {
         const unsigned first = fuzz ? gen()%32 : mode==3 ? j*(n/2) : 0;
         const unsigned count = fuzz ? 1+gen()%(32-first) : mode==3 ? n/2 : n;
         bool dirty = bound < first+count;
         bound = std::max(bound,first+count);
         for (unsigned i=first; i<first+count; ++i) {
            if (fuzz && gen()%5==0) continue;
            Binding b{(uint64_t(gen())<<32) | gen(), uint32_t(gen())};
            if (fuzz && gen()%4==0) b={};
            if (current[i].base!=b.base || current[i].size!=b.size) {
               state.modified |= 1u<<i;
               dirty=true;
            }
            current[i]=b;
         }
         if (dirty) baseline+=4*bound;
      }
      const uint32_t wanted = er11_active_vbs(bound, known, valid);
      const uint32_t active = er11_vfd_packet(state, wanted, bound);
      if (active) {
         std::fill_n(packet,130,0xdeadbeefu);
         er11_vfd_write(packet+1,current,active,hdr);
         assert(packet[0]==0xdeadbeefu && packet[1+4*__builtin_popcount(active)]==0xdeadbeefu);
         state = {active,0};
         packed+=4*__builtin_popcount(active);
      }
      // Decode independently, including draws with no new VB writes and
      // draws following a full state replay.
      unsigned off=1;
      for (unsigned i=0;i<bound;i++) {
         const bool used = !known || (valid & (1u<<i));
         if (!(state.emitted & (1u<<i))) {
            assert(!used);
            continue;
         }
         assert(packet[off]==hdr(i));
         if (used) {
            uint64_t addr = uint64_t(packet[off+1]) | (uint64_t(packet[off+2])<<32);
            assert(addr==current[i].base && packet[off+3]==current[i].size);
         }
         off+=4;
      }
   }
   printf("VFD mode %u 100000 draws dense=%u packed=%u dwords\n",mode,baseline,packed);
   if (mode) assert(packed<=baseline);
}

int main()
{
   for (unsigned m=0;m<4;++m) exercise(m);
   er11_vfd_state state{0,UINT32_MAX};
   unsigned streams=0, words=0;
   for (unsigned draw=0;draw<100000;draw++) {
      const unsigned wanted=1u<<(draw%32);
      const uint32_t packet=er11_vfd_packet(state,wanted,32);
      if (packet) {
         ++streams;
         words+=4*__builtin_popcount(packet);
         state={packet,0};
      }
      assert((state.emitted & wanted)==wanted);
   }
   assert(streams==1 && words==128);
   printf("VFD rotating layout 100000 draws streams=%u words=%u\n",streams,words);
   std::mt19937 gen(7238);
   er11_params cached = {};
   uint32_t reference[40] = {}, uploaded[40] = {};
   for (unsigned i=0; i<100000; ++i) {
      const unsigned ubo=gen()%11, constants=1+gen()%2;
      const unsigned n=er11_vs_vec4s(constants,ubo)*4;
      assert(n<=40);
      if (gen()%3) reference[gen()%40] = gen();
      if (!er11_match(cached, reference,n)) {
         memcpy(uploaded,reference,n*4);
         er11_remember(cached,reference,n,0x1000);
      } else {
         memcpy(uploaded,cached.words,n*4);
      }
      assert(!memcmp(reference,uploaded,ubo*16));
      assert(!memcmp(reference,uploaded,constants*16));
   }
   puts("VS parameters 100000 visible range comparisons passed");
}
