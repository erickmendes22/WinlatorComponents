#include "tu_a7xx_autotune_policy.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
int main()
{
   assert(tu_a7xx_preference(3, 100, 100, 200, 0) == 0);
   assert(tu_a7xx_preference(4, 4, 0, 200, 1) == 0);
   assert(tu_a7xx_preference(4, 4, 100, 200, 0) == 1);
   assert(tu_a7xx_preference(4, 4, 200, 100, 1) == 2);
   assert(tu_a7xx_preference(4, 4, 95, 100, 1) == 1);
   assert(tu_a7xx_preference(4, 4, 96, 100, 1) == 0);
   assert(tu_a7xx_preference(4, 4, 100, 100, 0) == 0);
   assert(tu_a7xx_preference(4, 4, 19200001, 100, 0) == 0);
   for (bool prior : {false, true}) {
      for (uint32_t pref = 0; pref <= 2; ++pref) {
         unsigned probes = 0;
         bool best = pref == 1 || (pref == 0 && prior);
         for (uint32_t n = 0; n < 512; ++n)
            probes += tu_a7xx_choose_sysmem(prior, pref, n) != best;
         assert(probes == (pref ? 8u : 64u));
      }
   }
   puts("A7xx adaptive policy: all tests passed");
}
