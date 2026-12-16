// SPDX-License-Identifier: MIT
// Host microbenchmark. Normal cached memory, model encoders, no Android or GPU timing.
// Compile against the Mesa include/ and src/freedreno/vulkan/ directories after er9.patch.
#include <er8.h>
#include <er_push.h>
#include <tu_gen78_r8.h>
#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>
struct Entry {
   VkDescriptorType descriptor_type;
   unsigned descriptor_count, dst_offset, dst_stride;
   const void *immutable_samplers;
   size_t src_offset;
   bool copy_immutable_samplers;
};
struct Template {unsigned entry_count; Entry entry[16];};
struct Payload {uint64_t a,b,c;};
static_assert(sizeof(Payload)==sizeof(VkDescriptorImageInfo) && sizeof(Payload)==sizeof(VkDescriptorBufferInfo));
struct Slot {uint32_t d[16];};
static Slot image[1024];
static constexpr unsigned calls=1719;
static Payload input[calls][16];
static inline void encode(VkDescriptorType t,uint32_t *dst,const void *p) {
   auto *s=static_cast<const Payload*>(p);
   switch(t){
   case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:
      for(unsigned i: {0u,16u}) {
         std::memset(dst+i,0,64);
         dst[i]=s->a; dst[i+1]=s->a>>32; dst[i+2]=s->b; dst[i+3]=s->c+i;
      }
      break;
   case VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE: std::memcpy(dst,&image[s->b%1024],64);break;
   case VK_DESCRIPTOR_TYPE_SAMPLER: std::memcpy(dst,&image[s->a%1024],16);std::memset(dst+4,0,48);break;
   default: __builtin_trap();
   }
}
template<bool direct>
__attribute__((noinline)) static void replay(const Template &t, const er8_run *plan,
   unsigned count, unsigned words, uint32_t *out) {
   alignas(64) uint32_t host[16*32];
   for(unsigned i=0;i<calls;++i){
      auto *dest=direct ? out : host;
      if(direct && count) er8_encode(plan,count,dest,input[i],encode);
      else tu_r8_encode_single(t.entry,t.entry_count,dest,input[i],encode);
      if(!direct) std::memcpy(out,host,words*4);
      out += words;
   }
}
int main(){
   std::mt19937 rng(900);
   for(auto &slot:image) for(auto &d:slot.d) d=rng();
   for(auto &row:input) for(auto &item:row) item={rng(),rng(),rng()};
   for(const char *shape: {"bbbbbbiiiiiissss","bibibibibibibibi","bbbbbbbbbbbbbbbb"}){
      Template t{};
      t.entry_count=16;
      er8_run runs[16];
      unsigned pos=0;
      for(unsigned j=0;j<16;++j) {
         auto type=shape[j]=='b'?VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:
                   shape[j]=='i'?VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:VK_DESCRIPTOR_TYPE_SAMPLER;
         unsigned width=shape[j]=='b'?32:16;
         t.entry[j]={type,1,pos,width,nullptr,j*sizeof(Payload),false};
         pos+=width;
      }
      assert(er_full_push(&t,pos*4,32));
      unsigned n=std::strchr(shape,'i')?er8_plan(runs,t.entry,16):0;
      std::vector<uint32_t> ref(pos*calls),out(pos*calls);
      auto a=[&](){replay<false>(t,runs,n,pos,ref.data());};
      auto b=[&](){replay<true>(t,runs,n,pos,out.data());};
      a(); b(); assert(ref==out);
      auto time=[](auto f){
         auto start=std::chrono::steady_clock::now();
         for(unsigned i=0;i<24;++i) {f();asm volatile("" ::: "memory");}
         return std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count()/24;
      };
      std::array<double,31> old{},cur{},gain{};
      for(unsigned i=0;i<old.size();++i) {
         if(i%2) {old[i]=time(a);cur[i]=time(b);}
         else {cur[i]=time(b);old[i]=time(a);}
         gain[i]=old[i]-cur[i];
         assert(ref==out);
      }
      for(auto *v:{&old,&cur,&gain}) std::sort(v->begin(),v->end());
      printf("%s  ER8 %.1f us  ER9 %.1f us  paired saving %.1f us [Q1 %.1f Q3 %.1f]  bytes %u\n",shape,old[15],cur[15],gain[15],gain[7],gain[23],calls*pos*4);
   }
   for(unsigned pct:{0,50,90,100}) {
      unsigned skipped=0;
      bool prior=false,fs=false;
      for(unsigned i=0;i<1026;++i) {
         bool full=i%16==0;
         const bool placeholder=rng()%100<pct;
         skipped+=4*er9_reuse_placeholders(!full,placeholder,prior);
         skipped+=!er8_emit_load(!full,true,true,fs);
      }
      printf("Placeholder %u%%, 1026 binds, restore every 16, empty FS params, %u groups / %u bytes omitted\n",pct,skipped,skipped*12);
   }
}
