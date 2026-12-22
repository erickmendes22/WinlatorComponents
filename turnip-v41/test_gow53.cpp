// SPDX-License-Identifier: MIT
#include <cassert>
#include <cstring>
#include <climits>
#include "gow53.h"
int main() {
   const auto count=sizeof(profiles53)/sizeof(profiles53[0]);
   assert(count>1 && count<=256);
   assert(gow53_policy_for(UINT_MAX)==profiles53);
   assert(gow53_policy_for(count)==profiles53);
   const auto &base=profiles53[0];
   assert(base.load==8 && base.phi==2 && base.copy==1 && base.alu==1);
   assert(base.outstanding_sy==8 && base.outstanding_ss==8 && !base.issue && !base.latency);
   assert(!base.inputs && !base.expensive && !base.critical && base.penalty==3);
   unsigned compute=0;
   for(unsigned i=1;i<count;++i){
      const auto &p=*gow53_policy_for(i);
      for(unsigned j=0;j<i;++j)assert(std::memcmp(p.key,profiles53[j].key,sizeof(p.key)));
      assert(p.outstanding_sy && p.outstanding_ss && p.load && p.alu && p.phi);
      if(p.key[0]) {
         assert(p.key[1] && p.key[2] && p.key[3]);
         ++compute;
      } else assert(!p.key[1] && !p.key[2] && !p.key[3] && !p.extra);
   }
   assert(compute && compute<count-1);
}
