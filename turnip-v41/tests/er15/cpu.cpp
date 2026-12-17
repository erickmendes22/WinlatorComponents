// SPDX-License-Identifier: MIT
#include <algorithm>
#include <cassert>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <thread>
#include <vector>
#include <time.h>
#include <sys/ioctl.h>
#include <unistd.h>
enum VkResult {VK_SUCCESS, VK_TIMEOUT, VK_ERROR_UNKNOWN};
enum { TU_CS_MODE_SUB_STREAM=1, KGSL_TIMESTAMP_RETIRED=2, IOCTL_KGSL_DEVICE_WAITTIMESTAMP_CTXTID=3 };
#include "er15.h"
#include "er15_poll.h"
struct tu_bo { void *map; uint64_t iova; };
struct tu_bo_array {tu_bo **bos; unsigned bo_count;};
struct tu_cs_memory { uint32_t *map; uint64_t iova; bool writeable; };
struct tu_cs {
   uint32_t *start,*cur,*reserved_end,*end;
   int mode; bool writeable; VkResult status;
   tu_bo_array read_only,read_write;
   tu_bo *refcount_bo;
};
static inline uint32_t align(uint32_t a,uint32_t b){return (a+b-1)&~(b-1);}
static inline uint32_t tu_cs_get_space(tu_cs *c){return c->end-c->cur;}
static VkResult tu_cs_reserve_space(tu_cs *c, uint32_t) {return c->status=VK_ERROR_UNKNOWN;}
// In production this is a call to a separate translation unit.
__attribute__((noinline)) VkResult tu_cs_alloc(tu_cs *,uint32_t,uint32_t,tu_cs_memory *);

struct Info {unsigned chip=8;} info;
struct Phys { Info *info; } phys{&info};
struct tu_device {Phys *physical_device; int fd;} device{&phys,0};
struct tu_queue {
   tu_device *device;
   struct {uint32_t id;} kgsl_contexts[1];
   int fence;
   uint32_t er15_retired;
};
struct kgsl_device_waittimestamp_ctxtid {uint32_t context_id,timestamp;int timeout;};
static uint32_t retired,reads,waits;
static int fault,delay;
static bool abandoned;
static bool kgsl_context_abandoned(tu_queue*,uint32_t) {return abandoned;}
static int get_relative_ms(uint64_t t){return t?delay:0;}
static bool kgsl_record_context_fault(tu_queue*,uint32_t,int e){return e==ENOENT;}
static bool kgsl_recovery_enabled(tu_device*){return true;}
static VkResult kgsl_timestamp_error(tu_device*,uint32_t,uint32_t,const char*,int){return VK_ERROR_UNKNOWN;}
static int kgsl_read_timestamp(tu_device*,uint32_t,uint32_t type,uint32_t *out){
   assert(type==KGSL_TIMESTAMP_RETIRED);
   ++reads;
   if(fault){errno=fault;return -1;}
   *out=retired;return 0;
}
static int fake_wait(int,int,kgsl_device_waittimestamp_ctxtid *arg){
   ++waits;assert(arg->timeout==delay);
   if(fault){errno=fault;fault=0;return -1;}
   return 0;
}
#define p_atomic_read(p) __atomic_load_n((p),__ATOMIC_ACQUIRE)
#define vk_errorf(dev,err,...) (err)
#define ioctl fake_wait
#include "units.inc"
#undef ioctl
static uint32_t mem[3][65536];
static tu_bo bos[]={{mem[0],0x1212300000ull},{mem[1],0x5050000000ull},{mem[2],0x6666000000ull}};
static tu_bo *refs[]={bos,bos+1};
static tu_cs state(unsigned which,unsigned pos,unsigned space) {
   auto p=mem[which]+pos;
   return {p,p,p,p+space,TU_CS_MODE_SUB_STREAM,which==1,VK_SUCCESS,
           {refs,1},{refs,2},which==2?bos+2:nullptr};
}
static void alloc_test() {
   std::mt19937 rng(0x81a52);
   for(unsigned i=0;i<250000;++i){
      unsigned n=rng()%128, width=(rng()&1)?1:16, required=n*width+width-1;
      auto a=state(rng()%3,rng()%1024, (i%3==0)?required:(i%3==1&&required)?required-1:4096);
      if(i%11==0)a.status=VK_ERROR_UNKNOWN;
      auto b=a;
      tu_cs_memory l={},r={};
      auto x=tu_cs_alloc(&a,n,width,&l);
      auto y=width==1?er15_alloc<1>(&b,n,&r):er15_alloc<16>(&b,n,&r);
      assert(x==y && l.map==r.map && l.iova==r.iova && l.writeable==r.writeable);
      assert(a.start==b.start && a.cur==b.cur && a.reserved_end==b.reserved_end && a.status==b.status);
   }
}
static void poll_test(){
   tu_queue q{&device,{{13}},12,0};
   auto poll=[&](unsigned t,uint64_t timeout=0,unsigned id=13){return wait_timestamp_safe(&q,id,t,timeout);};
   retired=8;
   assert(poll(9)==VK_TIMEOUT && reads==1);
   assert(poll(4)==VK_SUCCESS && poll(8)==VK_SUCCESS && reads==2);
   assert(poll(9)==VK_TIMEOUT && reads==3);
   retired=0;
   assert(poll(1,0,14)==VK_TIMEOUT && reads==4);
   assert(poll(3,100)==VK_TIMEOUT && reads==5);
   delay=1;
   assert(poll(3,100)==VK_SUCCESS && waits==1);
   for(int e:{EINTR,EAGAIN,EPROTO}){
      fault=e;unsigned n=waits;assert(poll(3,100)==VK_SUCCESS && waits==n+2);
   }
   fault=EIO;assert(poll(10)==VK_ERROR_UNKNOWN && q.er15_retired==8);
   fault=ENOENT;assert(poll(10)==VK_SUCCESS && q.er15_retired==8);
   fault=0;abandoned=true;assert(poll(11)==VK_SUCCESS && q.er15_retired==8);abandoned=false;
   info.chip=7;assert(poll(1)==VK_TIMEOUT);info.chip=8;
   er15_confirm(&q.er15_retired,12,13);assert(q.er15_retired==8);
   er15_submitted(&q.er15_retired,12,1);assert(poll(1)==VK_TIMEOUT);
   er15_confirm(&q.er15_retired,12,9);assert(q.er15_retired==UINT32_MAX);
   for(uint32_t stamp:{0u,9u,10u,0x80000000u,UINT32_MAX}){
      uint32_t slot=7;er15_submitted(&slot,10,stamp);
      assert(!er15_proven(&slot,1));
   }
   uint32_t slot=0;
   std::vector<std::thread> workers;
   for(unsigned j=0;j<4;j++)
      workers.emplace_back([&,j]{for(unsigned i=1;i<50000;i++) {
         er15_confirm(&slot,200000,i*4+j);
         assert(!er15_proven(&slot,200000));
      }});
   er15_disable(&slot);
   for(auto &w:workers)w.join();
   assert(slot==UINT32_MAX);
   for(unsigned batch:{1,2,4,8,16}){
      q.er15_retired=0;reads=0;
      for(unsigned i=1;i<=32000;i++){
         q.fence=int(retired=((i-1)/batch+1)*batch);
         assert(poll(i)==VK_SUCCESS);
      }
      assert(reads==32000/batch);
      printf("completed_per_read=%u polls=32000 kernel_reads=%u\n",batch,reads);
   }
   q.er15_retired=0;reads=0;
   for(unsigned i=1;i<=32000;i++){
      q.fence=i;retired=i-1;assert(poll(i)==VK_TIMEOUT);
   }
   assert(reads==32000);
}
#ifndef VERIFY_ONLY
static double clock_ns(clockid_t clock){
   timespec t;clock_gettime(clock,&t);return double(t.tv_sec)*1e9+t.tv_nsec;
}
template<bool fast,unsigned align>
static inline void emit(tu_cs &cs,unsigned count){
   tu_cs_memory m;
   auto r=fast?er15_alloc<align>(&cs,count,&m):tu_cs_alloc(&cs,count,align,&m);
   assert(r==VK_SUCCESS);
   m.map[0]=uint32_t(m.iova);
   asm volatile("" :: "r"(m.map),"r"(m.iova),"r"(m.writeable):"memory");
}
template<bool fast>
static void draw(unsigned seed){
   auto cs=state(0,seed%16,64000);
   for(unsigned i=0;i<96;i++){
      emit<fast,16>(cs,12+((seed+i)&15));
      emit<fast,1>(cs,5);
      emit<fast,1>(cs,4*(1+((seed+i)%10)));
      if(i%3==0)emit<fast,1>(cs,9);
   }
}
static double run(bool fast){
   double t=clock_ns(CLOCK_THREAD_CPUTIME_ID);
   if(fast)for(unsigned i=0;i<5000;i++)draw<true>(i);
   else for(unsigned i=0;i<5000;i++)draw<false>(i);
   return (clock_ns(CLOCK_THREAD_CPUTIME_ID)-t)/480000.;
}
// Real Linux ioctl overhead, deterministic completed groups. This does not
// measure the KGSL kernel or execution time of an Android frame.
template<bool fast>
static double probe(int fd,unsigned batch,unsigned *calls){
   uint32_t slot=0;unsigned n=0;
   unsigned count=0;
   auto start=clock_ns(CLOCK_THREAD_CPUTIME_ID);
   for(unsigned i=0;i<2048;i++){
      slot=0;
      for(unsigned t=1;t<=32;t++){
         if(fast && er15_proven(&slot,t))continue;
         int value=0;
         int result=ioctl(fd,FIONREAD,&value);
         ++count;
         assert(result==0 && value==32);
         // Restrict progress observed by this request to the specified group.
         uint32_t now=batch?std::min(unsigned(value),((t-1)/batch+1)*batch):t-1;
         if(fast && now>t)er15_confirm(&slot,32,now);
         n+=now<t;
      }
   }
   auto elapsed=clock_ns(CLOCK_THREAD_CPUTIME_ID)-start;
   assert(n==(batch?0u:65536u));
   assert(count==(fast&&batch?65536u/batch:65536u));
   *calls=count;
   return elapsed/65536;
}
static void poll_cost(){
   int pool[2];int rc=pipe(pool);assert(rc==0);
   char data[32]={};auto len=write(pool[1],data,32);assert(len==32);
   for(int j=0;j<11;j++)for(unsigned batch:{0,1,2,4,8}){
      double time[2]={};unsigned calls[2]={};
      for(unsigned k:{0,1}){
         bool test=(j+k)&1;
         time[test]=test?probe<true>(pool[0],batch,&calls[1]):probe<false>(pool[0],batch,&calls[0]);
      }
      printf("poll_ns %u %u %u %.4f %.4f\n",batch,calls[0],calls[1],time[0],time[1]);
   }
   close(pool[0]);close(pool[1]);
}
#endif
int main(){
   alloc_test();poll_test();
   puts("allocation and KGSL tests passed");
#ifndef VERIFY_ONLY
   poll_cost();
   run(true);run(false);
   for(int i=0;i<17;i++){
      double t[2]={};for(int k:{0,1}){bool fast=(i+k)&1;t[fast]=run(fast);}
      printf("draw_ns %.4f %.4f\n",t[0],t[1]);
   }
#endif
}
