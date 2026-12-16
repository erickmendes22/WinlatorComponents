// SPDX-License-Identifier: MIT
#include <cassert>
#include <cstdio>
#include "er6_pass.h"
int main() {
   unsigned n = 0;
   for (unsigned g=6;g<=8;++g)
   for (unsigned d=0;d<100;++d)
   for (unsigned a=1;a<=5;++a)
   for (unsigned l=0;l<=a;++l)
   for (unsigned k=0;k<=a;++k)
   for (unsigned m=1;m<=4;m*=2)
   for (unsigned clear=0;clear<2;++clear)
   for (unsigned z=0;z<2;++z)
   for (unsigned dim=0;dim<4;++dim) {
      const unsigned w[]={4096,1280,1280,2048},h[]={4096,720,736,2048};
      const unsigned t = er6_resume(g,d,w[dim],h[dim],a,z,l,k,m,clear);
      if (g<8 || m!=1 || d<5 || clear || l!=a || dim>1 || d>40)
         assert(!t);
      else if (dim==0)
         assert(t==unsigned(d<=24 && a==1 && z));
      else if (z || a==1 || a==5)
         assert(!t);
      else if (a==2)
         assert(t==((d<=12 && k)?3u:0u));
      else
         assert(t==(k>=3?2u:0u));
      ++n;
   }
   printf("ER6: %u render mode eligibility checks passed\n",n);
}
