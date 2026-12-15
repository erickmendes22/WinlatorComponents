#include "tu_a7xx_r5.h"
#include <cassert>
#include <cstdio>
#include <type_traits>
int main() {
   static_assert(std::is_trivially_copyable<tu_a7xx_bind_key>::value);
   static_assert(std::is_trivially_copyable<tu_a7xx_push_key>::value);
   uint32_t stream[32] = {}, shader = 0, layout = 0;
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
   tu_a7xx_push_key p{}; p.layout=&layout; p.count=2; p.iova=0x4000;
   p.addr[0]=0x100000; p.addr[1]=0x200000; p.range[0]=4096; p.range[1]=1024;
   auto q=p; q.iova=0; assert(p.same(q));
   q.addr[1]++; assert(!p.same(q)); q=p;
   q.range[0]++; assert(!p.same(q)); q=p;
   q.count++; assert(!p.same(q)); q=p;
   q.set++; assert(!p.same(q)); q=p;
   q.layout=nullptr; assert(!p.same(q)); q=p;
   p.iova=0; assert(!p.same(q)); p=q;
   p.count=9; q.count=9; assert(!p.same(q));
   puts("R5 exact stream and descriptor key tests passed");
}
