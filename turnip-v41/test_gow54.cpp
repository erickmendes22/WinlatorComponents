// SPDX-License-Identifier: MIT
#include "gow49.h"
#include <cassert>
int main() {
   using gow49::mrt54;
   for (unsigned p=0; p<=100; ++p) {
      assert(mrt54(1,p,708,1259,8,8)==p);
      assert(mrt54(5,p,708,1259,8,7)==p);
      assert(mrt54(5,p,708,1259,7,8)==p);
      assert(mrt54(5,p,1259,708,8,8)==p);
      assert(mrt54(5,p,100,125,8,8)==p);
      assert(mrt54(5,p,100,126,8,8)==((p>=95 && p<99) ? 99 : p));
   }
}
