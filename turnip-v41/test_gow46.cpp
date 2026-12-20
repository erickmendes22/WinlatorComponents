// SPDX-License-Identifier: MIT
#include "gow46.h"
#include <cassert>
#include <cstdio>
#include <random>
int main() {
   std::mt19937 gen(46);
   unsigned hits=0,eligible=0;
   for(unsigned n=1;n<127;n++){
      gow46_packet p{};
      uint32_t words[128]={};
      for(unsigned j=0;j<4096;j++){
         if(j%115==0) p={};
         unsigned header=(j/43)%7;
         if((j%3)==0)words[gen()%n]^=1u<<(gen()%32);
         bool expected = p.count && n<=32 && p.header==header;
         if(expected)for(unsigned i=0;i<n;i++) expected &= p.payload[i]==words[i];
         bool same=gow46_equal(p,header,words,n);
         assert(same==expected);
         if(n<=32)eligible++;
         if(same){hits++;assert(p.iova && p.writeable==bool(p.iova&1));}
         else gow46_store(p,header,words,n,1+j,(1+j)&1);
         if(n<=32)for(unsigned i=0;i<n;i++) {
             words[i]^=1;
             assert(!gow46_equal(p,header,words,n));
             words[i]^=1;
         }
         assert(!gow46_equal(p,header+1,words,n));
         assert(!gow46_equal(p,header,words,n+1));
      }
   }
   printf("PASS 516096 synthetic packets, %u eligible, %u allocations avoided\n",eligible,hits);
}
