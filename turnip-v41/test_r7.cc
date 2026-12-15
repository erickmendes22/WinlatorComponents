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
   tu_gen78_graphics_key g{a.cursor,a.cursor,&shader,stream,stream+1,10,true};
   auto h=g;
   assert(g.same(h));
   h.main.cur=stream+5; assert(!g.same(h)); h=g;
   h.draw.cur=stream+5; assert(!g.same(h)); h=g;
   h.main.entries++; assert(!g.same(h)); h=g;
   h.draw.entries++; assert(!g.same(h)); h=g;
   h.program=nullptr; assert(!g.same(h)); h=g;
   h.pass=stream+2; assert(!g.same(h)); h=g;
   h.subpass=stream+3; assert(!g.same(h)); h=g;
   h.draws++; assert(!g.same(h)); h=g;
   h.valid=false; assert(!g.same(h)); h=g;
   g.valid=false; assert(!g.same(h));
   puts("R7 compute/graphics exact-state and generation tests passed");
}
