// SPDX-License-Identifier: MIT
#include <er8.h>
#include <er11.h>
#include <tu_gen78_r8.h>
#include <cstring>
#include <cassert>
#include <cstdio>
#include <random>
#include <chrono>
#include <algorithm>
struct Entry {
   VkDescriptorType descriptor_type;
   uint32_t descriptor_count, dst_offset, dst_stride, buffer_offset;
   void *immutable_samplers;
   size_t src_offset, src_stride;
   bool copy_immutable_samplers;
};
static constexpr auto B=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
static constexpr auto I=VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
static constexpr auto W=VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
static constexpr auto S=VK_DESCRIPTOR_TYPE_SAMPLER;
int main() {
   std::mt19937 rng(82411);
   Entry e[65]{};
   uint32_t host[2048]{};
   alignas(64) uint32_t src[512]{}, before[2050]{}, after[2050]{};
   for(auto &n:src) n=rng();
   unsigned seen=0, direct=0;
   const VkDescriptorType types[]={B,I,W,S};
   // Model dispatch and 128/64 byte writes only. No device cost claim.
   auto write=[](VkDescriptorType t,uint32_t *p,const void *in) {
      const auto *s=static_cast<const uint32_t *>(in);
      if (t==B) {
         p[3]=p[19]=128; p[4]=p[20]=94; memset(p+5,0,44); memset(p+21,0,44);
         p[0]=p[16]=s[0]; p[1]=p[17]=s[1]; p[2]=s[4]/2; p[18]=s[4];
      } else if(t==S) {
         memcpy(p,s,16); memset(p+4,0,48);
      } else {
         memcpy(p,s+(t==W?8:0),64);
      }
   };
   for(unsigned round=0;round<60000;round++) {
      unsigned count=1+rng()%64,offset=0,bytes=0;
      bool paired=false;
      for(unsigned i=0;i<count;i++){
         auto t=i && rng()%3 ? e[i-1].descriptor_type : types[rng()%4];
         unsigned width=t==B?32:16;
         paired |= t==B;
         if(rng()%12==0) bytes=rng()%32*4;
         e[i]={t,1,offset,width,0,nullptr,bytes,er8_stride(t),false};
         offset+=width; bytes+=er8_stride(t);
      }
      assert(er11_paired_layout(e,count,offset*4,B,I,W,S)==paired);
      seen+=count; direct+=paired;
      memset(before,0x55,sizeof before);memset(after,0x55,sizeof after);
      tu_r8_encode_single(e,count,host,src,write);
      memcpy(before+1,host,offset*4);
      tu_r8_encode_single(e,count,after+1,src,write);
      assert(!memcmp(before,after,sizeof before));
      unsigned j=rng()%count;
      e[j].dst_stride^=48;
      assert(!er11_paired_layout(e,count,offset*4,B,I,W,S));
      e[j].dst_stride^=48;
      e[j].dst_offset++;
      assert(!er11_paired_layout(e,count,offset*4,B,I,W,S));
      e[j].dst_offset--;
      e[j].copy_immutable_samplers=true;
      assert(!er11_paired_layout(e,count,offset*4,B,I,W,S));
   }
   printf("PASS %u mixed entries, %u eligible of 60000 exact templates\n",seen,direct);
   static_assert(sizeof(VkDescriptorBufferInfo)==24 && sizeof(VkDescriptorImageInfo)==24);
   // A 16-entry mixed push with ten buffers, three textures, three samplers.
   unsigned dst=0;
   for(unsigned i=0;i<16;i++) {
      auto t=i<10?B:i<13?I:S;
      unsigned w=t==B?32:16;
      e[i]={t,1,dst,w,0,nullptr,i*24,24,false}; dst+=w;
   }
   assert(er11_paired_layout(e,16,dst*4,B,I,W,S) && dst==416);
   auto bench=[&](bool staged){
      auto t0=std::chrono::steady_clock::now();
      for(unsigned i=0;i<65536;i++) {
         src[i%96]=i;
         if(staged) {
            tu_r8_encode_single(e,16,host,src,write);
            memcpy(after,host,dst*4);
         }
         else tu_r8_encode_single(e,16,after,src,write);
         asm volatile(""::"r"(after):"memory");
      }
      return std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-t0).count()/65536;
   };
   double x[15],y[15];
   bench(false);bench(true);
   for(int r=0;r<15;r++) {
      if(r%2) { x[r]=bench(false);y[r]=bench(true); }
      else { y[r]=bench(true);x[r]=bench(false); }
   }
   std::sort(x,x+15);std::sort(y,y+15);
   printf("Traffic model ns/push direct=%.3f staged=%.3f\n",x[7],y[7]);
}
