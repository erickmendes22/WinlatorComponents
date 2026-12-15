#include <assert.h>
#include <stdio.h>
#include "ir3_a7xx_policy.h"
int main(void)
{
   assert(ir3_a7xx_gcm_pressure(7,96)==48);
   assert(ir3_a7xx_gcm_pressure(7,64)==32);
   assert(ir3_a7xx_gcm_pressure(8,128)==0);
   for (unsigned gen=6;gen<=8;++gen)
      for (unsigned internal=0;internal<=1;++internal)
         for (unsigned stage=0;stage<=1;++stage)
            for (int opt=-1;opt<=2;++opt)
               assert(ir3_a7xx_use_gcm(gen,internal,stage,opt)==
                      (gen==7 && !internal && stage && opt==-1));
   const bool top[] = {false,true,false,true,false};
   for(unsigned gen=6;gen<=8;++gen){
      unsigned passes=ir3_a7xx_prefetch_passes(gen), visits[5]={0}, order[5], count=0;
      for(unsigned p=0;p<passes;++p)
         for(unsigned i=0;i<5;++i)
            if(ir3_a7xx_prefetch_visit(passes,p,top[i])){++visits[i]; order[count++]=i;}
      assert(count==5);
      for(unsigned i=0;i<5;++i) assert(visits[i]==1);
      if(gen==7) assert(order[0]==1 && order[1]==3 && order[2]==0 && order[3]==2 && order[4]==4);
      else for(unsigned i=0;i<5;++i) assert(order[i]==i);
   }
   puts("A7xx R4 compiler policy tests passed");
   return 0;
}
