#include "tu_a7xx_cache.h"
#include <cassert>
#include <cstdio>
#include <type_traits>
int main()
{
   using Entry = tu_a7xx_cache_entry<256, 64>;
   static_assert(std::is_trivially_copyable<Entry>::value, "reset-safe cache");
   Entry cache[4]{};
   uint32_t pc[64]{};
   uint64_t desc[8]{};
   pc[4] = 0x1234;
   desc[3] = 0x1122334455667788ull;
   auto &e = cache[2];
   assert(!e.matches(7, 8, pc, sizeof(pc), desc, sizeof(desc)));
   e.store(7, 8, pc, sizeof(pc), desc, sizeof(desc), 0x1000, 11);
   assert(e.matches(7, 8, pc, sizeof(pc), desc, sizeof(desc)));
   assert(e.value_size == 11 && e.iova == 0x1000);
   pc[4] ^= 1;
   assert(!e.matches(7, 8, pc, sizeof(pc), desc, sizeof(desc)));
   pc[4] ^= 1;
   desc[3] ^= 1ull << 50;
   assert(!e.matches(7, 8, pc, sizeof(pc), desc, sizeof(desc)));
   desc[3] ^= 1ull << 50;
   assert(!e.matches(8, 8, pc, sizeof(pc), desc, sizeof(desc)));
   assert(!e.matches(7, 9, pc, sizeof(pc), desc, sizeof(desc)));
   assert(!e.matches(7, 8, pc, sizeof(pc)-4, desc, sizeof(desc)));
   assert(!e.matches(7, 8, pc, sizeof(pc), desc, sizeof(desc)+8));
   e.store(9, 9, pc, sizeof(pc), desc, sizeof(desc), 0x2000, 13);
   assert(!e.matches(7, 8, pc, sizeof(pc), desc, sizeof(desc)));
   assert(e.matches(9, 9, pc, sizeof(pc), desc, sizeof(desc)));
   memset(cache, 0, sizeof(cache));
   assert(!e.matches(9, 9, pc, sizeof(pc), desc, sizeof(desc)));
   tu_a7xx_cache_entry<64, 1> params{};
   uint32_t d[12] = {16,8,1,0,0,0,0,64,0,0,0,6};
   params.store(0,0,d,48,nullptr,0,0x3000,48);
   assert(params.matches(0,0,d,48,nullptr,0));
   d[7] = 128;
   assert(!params.matches(0,0,d,48,nullptr,0));
   d[7] = 64;
   assert(!params.matches(0,0,d,16,nullptr,0));
   assert(params.matches(0,0,d,48,nullptr,0));
   for (unsigned i=0;i<10000;i++) {
      assert(params.matches(0,0,d,48,nullptr,0));
      assert(params.iova==0x3000);
   }
   puts("A7xx immutable-cache tests passed");
}
