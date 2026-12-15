#include "tu_gen78_r6.h"
#include <cassert>
#include <cstdio>
#include <type_traits>
int main() {
   static_assert(std::is_trivially_copyable<tu_a7xx_bind_key>::value);
   uint32_t stream[32] = {}, shader = 0;
   tu_a7xx_bind_key a{{stream+4,stream,stream+32,1,1,0},&shader,0x1000,0x2000,64,12,true};
   auto b = a;
   assert(a.same(b));
   b.cursor.cur=stream+5; assert(!a.same(b)); b=a;
   b.cursor.entries++; assert(!a.same(b)); b=a;
   b.cursor.ro++; assert(!a.same(b)); b=a;
   b.cursor.rw++; assert(!a.same(b)); b=a;
   b.cursor.start=stream+1; assert(!a.same(b)); b=a;
   b.cursor.end=stream+16; assert(!a.same(b)); b=a;
   b.shader=nullptr; assert(!a.same(b)); b=a;
   b.shader_iova++; assert(!a.same(b)); b=a;
   b.shader_size++; assert(!a.same(b)); b=a;
   b.load_iova++; assert(!a.same(b)); b=a;
   b.load_size++; assert(!a.same(b)); b=a;
   b.valid=false; assert(!a.same(b)); b=a;
   for (unsigned gen=5;gen<=9;++gen)
      for (unsigned half=0;half<=1;++half)
         for (unsigned cb=0;cb<=1;++cb)
            assert(tu_gen78_rebind_allowed(gen,half,cb) ==
                   (gen==7 || (gen==8 && !half && !cb)));
   puts("R6 exact state and Gen7/8 eligibility tests passed");
}
