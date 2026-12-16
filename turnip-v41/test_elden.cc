// SPDX-License-Identifier: MIT
#include <cassert>
#include <random>
#include "tu_elden.h"
int main(){
   struct V {uint64_t base; uint32_t size;} v[32]{}, ref[32]{};
   std::mt19937 rng(17);
   for(unsigned n=0;n<100000;n++){
      unsigned start=rng()%32, len=1+rng()%(32-start);
      bool delta=false, expected=false;
      for(unsigned i=start;i<start+len;i++){
         V next=n%3==0?ref[i]:n%3==1?V{}:V{uint64_t(rng())<<24,uint32_t(rng())};
         expected |= ref[i].base!=next.base || ref[i].size!=next.size;
         ref[i]=next;
         delta |= er_set_vb(v[i],next.base,next.size);
      }
      assert(delta==expected);
      for(int i=0;i<32;i++)assert(v[i].base==ref[i].base && v[i].size==ref[i].size);
   }
   for(int i=0;i<8;i++)assert(er_single_ssbo(i&1,i&2,i&4)==(i==3));
}
