// SPDX-License-Identifier: MIT
#include "gow52.h"
#include <cassert>
#include <cstring>
#include <cstdio>
int main(){
   const unsigned n=sizeof(gow52_profiles)/sizeof(*gow52_profiles);
   assert(n>1 && n<256);
   for(unsigned i=0;i<1024;i++){
      auto &p=*gow52_policy_for(i);
      if(i==0 || i>=n) {
         assert(&p==gow52_profiles && p.penalty==3 && p.outstanding_sy==8 && p.outstanding_ss==8);
         continue;
      }
      assert(p.outstanding_sy && p.outstanding_ss && p.outstanding_sy<=16 && p.outstanding_ss<=16);
      assert(p.penalty<=1024 && p.inputs<=128 && p.critical<=128);
      for(auto *c=p.moves;*c;c++)assert(strchr("lstmbxd",*c));
      for(unsigned j=0;j<i;j++){
         const auto &q=gow52_profiles[j];
         assert(p.tex!=q.tex || p.lod!=q.lod || p.loads!=q.loads || p.eq!=q.eq ||
                p.select_count!=q.select_count || p.shuffle!=q.shuffle || p.mul!=q.mul);
      }
   }
   printf("PASS %u scheduling profiles, unknown IDs preserve baseline\n",n-1);
}
