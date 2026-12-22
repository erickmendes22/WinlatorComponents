// SPDX-License-Identifier: MIT
#include <cassert>
#include <cerrno>
#include <cstdint>
#define KGSL_PERFCOUNTER_GROUP_UCHE 8
enum { IOCTL_KGSL_PERFCOUNTER_GET,IOCTL_KGSL_PERFCOUNTER_PUT,IOCTL_KGSL_PERFCOUNTER_READ };
struct kgsl_perfcounter_get {unsigned groupid,countable;};
struct kgsl_perfcounter_put {unsigned groupid,countable;};
struct kgsl_perfcounter_read_group {unsigned groupid,countable;unsigned long long value;};
struct kgsl_perfcounter_read {kgsl_perfcounter_read_group* reads;unsigned count;};
static int n,deny;
static int safe_ioctl(int fd,int op,void* arg){
   assert(fd==5);
   if(op==0){if(n==deny)return -1; ++n;}
   if(op==1)--n;
   if(op==2){
      auto*r=static_cast<kgsl_perfcounter_read*>(arg);
      assert(r->count==2 && r->reads[0].countable==38 && r->reads[1].countable==39);
      if(deny==2)return -1;
      r->reads[0].value=64;r->reads[1].value=32;
   }
   return 0;
}
#include "gow55_kgsl.h"
#include <cstring>
#include <initializer_list>
int main(){
   const float values[]={0.f,-0.f,1.f,-1.f,3.125f,1.e20f,1.e-20f};
   for(unsigned axis : {1u,2u})
      for(unsigned lane=0;lane<64;lane++)
         for(float a:values)for(float b:values){
            const float x=(lane&axis)?b:a, other=(lane&axis)?a:b;
            const float result=((lane&axis)==axis?x:other)-((lane&axis)==0?x:other);
            const float fine=b-a;
            assert(std::memcmp(&fine,&result,sizeof(float))==0);
         }
   for(deny=0;deny<4;deny++){
      Gow55Traffic t;
      t.begin(&t,5);t.sample(&t);
      if(deny<3)assert(!n && !t.owner.load());
      else{
         assert(n==2 && t.prior[0]==64);
         t.finish(&n);assert(n==2);
         t.last-=2000000;t.prior[0]=20;t.prior[1]=5;
         for(int i=0;i<64;++i)t.sample(&t);
      }
      t.finish(&t);assert(!n);
   }
}
