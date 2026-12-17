// SPDX-License-Identifier: MIT
#include "er11.h"
#include <cassert>
#include <cstdio>
#include <random>

int main()
{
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
