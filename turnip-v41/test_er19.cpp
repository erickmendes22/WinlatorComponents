// SPDX-License-Identifier: MIT
#include "er19.h"
#include <cassert>
#include <cstdio>
int main() {
   constexpr unsigned sizes[][2] = {{640,360},{854,480},{960,540},{1280,720},{1920,1080},{1600,900}};
   constexpr unsigned ids[] = {0x07010000,0x43020000,0x07030001,0x43050a01,0x43051401,
      0x44010000,0x44010200,0x44030000,0x44030a00,0x44030a20,0x44050000,0x44050001,
      0x44050100,0x44050a21,0x44050a31,0x44041430,0x44051431};
   unsigned checks=0;
   for(auto id:ids) for(auto &s:sizes) for(unsigned d=0;d<=160;d++)
   for(unsigned c=1;c<=7;c++) for(unsigned f=0;f<16;f++) {
      unsigned gen=id<0x44000000?7:8;
      unsigned pixels=(f&1)?s[0]*s[1]:s[0]*s[1]/2;
      bool actual=er19::resume(gen,id,d,s[0],s[1],pixels,c,c-!!(f&2),c-!!(f&4),c-!!(f&4),false,false,f&8);
      if(d<5 || d>40 || (f&10) || c==1 || c>6 || (gen==7&&d>16)) assert(!actual);
      if(c==3 && f==0 && d>=5 && d<=12) assert(actual);
      if(c==3 && f==0 && id==0x44050001 && d>=5 && d<=40) assert(actual);
      if(c==3 && f==1 && id==0x44050a31 && d>12) assert(!actual);
      ++checks;
   }
   assert(er19::prior(8,0x44050001,10032<<10)==80);
   assert(er19::prior(8,0x44050a21,10784<<10)==50);
   assert(er19::prior(8,0x44051431,16176<<10)==30);
   assert(er19::prior(8,0x44050a31,10<<20)==50);
   assert(er19::prior(7,0x43051401,2<<20)==65);
   assert(!er19::unified(6));
   printf("ER19 %u policy checks passed\n", checks);
}
