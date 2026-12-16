// SPDX-License-Identifier: MIT
#include <cassert>
#include <random>
#include "tu_elden.h"
int main(){
   for(unsigned d=0;d<90;d++){
      assert((er_direct_class(8,4096,4096,1,d,1,1,1024,2048)==4)==(d>=5 && d<=16));
      assert(!er_direct_class(8,4096,4096,1,d,1,1,1025,2048));
      assert((er_direct_class(8,1280,720,1,d,2,3,1280,720)==3)==(d>=5 && d<=8));
      assert((er_direct_class(8,1280,720,1,d,3,4,1280,720)==2)==(d>=17 && d<=24));
      assert(!er_direct_class(8,1280,720,1,d,0,4,1280,720));
   }
   for(unsigned d=0;d<=64;d++) for(unsigned a=0;a<=6;a++){
      assert(er_resume_sysmem(8,1280,720,1,d,a)==(d>=5 && d<=16 && a>=3));
      assert(!er_resume_sysmem(7,1280,720,1,d,a));
      assert(!er_resume_sysmem(8,1280,720,2,d,a));
      assert(!er_resume_sysmem(8,4096,4096,1,d,a));
   }
   for(unsigned gen=6;gen<=8;gen++) for(unsigned m=0;m<32;m++){
      bool batch=er_batch_sets(gen,m&1,m&2,m&4,m&8,m&16);
      assert(batch==(gen>=7 && !m));
      for(unsigned flags=0;flags<8;flags++){
         unsigned original[5]{1}, packed[5]{};
         unsigned a=1,b=0;
         if(!batch) packed[b++]=1;
         if(batch) packed[b++]=1;
         for(unsigned j=0;j<3;j++)if(flags&(1u<<j)){
            original[a++]=2+j; packed[b++]=2+j;
         }
         assert(a==b);
         for(unsigned j=0;j<a;j++) assert(original[j]==packed[j]);
      }
   }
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
