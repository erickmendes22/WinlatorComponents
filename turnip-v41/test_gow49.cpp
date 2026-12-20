// SPDX-License-Identifier: MIT
#include "gow49.h"
#include <cassert>
#include <cstdio>
int main() {
   using namespace gow49;
   struct Slot { uint32_t attachment; };
   Slot slots[6];
   for(auto& s:slots) s.attachment=UINT32_MAX;
   assert(unused_slots<Slot>(nullptr,0));
   assert(!unused_slots<Slot>(nullptr,5));
   assert(unused_slots(slots,5) && family(8,1280,720,1,5,6,12)==5);
   for(unsigned mask=0;mask<64;mask++){
      for(unsigned j=0;j<6;j++) slots[j].attachment=(mask&(1u<<j))?j:UINT32_MAX;
      for(unsigned n=0;n<=6;n++) assert(unused_slots(slots,n)==!(mask&((1u<<n)-1)));
   }
   assert(family(8,1280,720,1,5,6,12)==5);
   assert(family(8,1280,720,1,0,1,200)==1);
   assert(!family(8,1280,720,1,0,1,4));
   assert(!family(8,1280,720,1,4,6,12));
   assert(!family(8,1280,720,2,5,6,12));
   assert(!family(8,1280,720,1,5,5,12));
   assert(!family(8,960,540,1,5,6,12));
   assert(!family(7,1280,720,1,5,6,12));
   assert(distance(11,6,2)==4 && distance(11,9,2)==4 && distance(14,6,2)==4);
   assert(distance(10,3,2)==128 && !distance(10,3,1) && !distance(13,6,2));
   for(unsigned p=0;p<=100;p++){
      assert(probability(p,500,100,7,50)==p);
      assert(probability(p,500,100,50,7)==p);
      assert(probability(p,1125,1000,50,50)==p);
      for(unsigned a=1;a<256;a++)for(unsigned b=1;b<256;b++){
         unsigned x=probability(p,a,b,8,8);
         assert(x<=100 && (p==0 || p==100 ? x==p : x && x<100));
         if(a>b) assert(x<=p);
         if(a<b) assert(x>=p);
      }
   }
   assert(probability(50,100,200,8,8)==95 && probability(50,200,100,8,8)==5);
   struct Pass {
      unsigned attachment_count;
      struct { Slot color_attachments[5]; } subpasses[1];
      struct { bool load,store; unsigned clear_mask,samples; } attachments[6];
   } p{};
   p.attachment_count=6;
   for(unsigned i=0;i<5;i++) {
      p.subpasses[0].color_attachments[i].attachment=i;
      p.attachments[i]={true,true,0,1};
   }
   assert(direct49(&p,5,5) && direct49(&p,5,96));
   assert(!direct49(&p,1,12) && !direct49(&p,5,97));
   for(unsigned i=0;i<5;i++) {
      auto& a=p.attachments[i];
      a.store=false; assert(!direct49(&p,5,16)); a.store=true;
      a.load=false; assert(!direct49(&p,5,16)); a.load=true;
      a.clear_mask=1; assert(!direct49(&p,5,16)); a.clear_mask=0;
      a.samples=4; assert(!direct49(&p,5,16)); a.samples=1;
      p.subpasses[0].color_attachments[i].attachment=UINT32_MAX;
      assert(!direct49(&p,5,16));
      p.subpasses[0].color_attachments[i].attachment=i;
   }
   puts("GOW49 policy PASS");
}
