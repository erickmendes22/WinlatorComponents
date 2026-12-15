#include "tu_gen78_r8.h"
#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

enum Type { Storage, Ubo, Sampled, Image, Sampler, Dynamic, Inline, Accel };
struct Entry {
   Type descriptor_type;
   uint32_t descriptor_count, dst_offset, dst_stride;
   const void *immutable_samplers;
   size_t src_offset, src_stride;
   bool copy_immutable_samplers;
};
static auto classify(const Entry *p, uint32_t n) {
   return tu_r8_classify(p,n,Storage,Ubo,Sampled,Image,Sampler);
}
int main() {
   using K=tu_r8_template_kind;
   std::mt19937 rng(0x830750);
   std::array<uint32_t, 512> src{}, old{}, fast{};
   std::array<Entry,64> entries{};
   for (unsigned i=0;i<20000;i++) {
      for(auto &v:src) v=rng();
      old.fill(0xdeadbeef); fast=old;
      uint32_t n=1+rng()%entries.size();
      bool all_storage=(i%2)==0;
      for(uint32_t j=0;j<n;j++) entries[j]={all_storage?Storage:Type(rng()%5),1,
         uint32_t(rng()%500),uint32_t(1+rng()%8),nullptr,
         size_t(rng()%500)*4,size_t(4*(1+rng()%8)),false};
      auto encode=[](Type t,uint32_t *dst,const void *p){
         uint32_t v;std::memcpy(&v,p,sizeof(v));
         dst[0]=v^uint32_t(t);dst[1]=v+uint32_t(t);dst[2]=~v;
      };
      auto kind=classify(entries.data(),n);
      bool only=true;for(uint32_t j=0;j<n;j++)only&=entries[j].descriptor_type==Storage;
      assert(kind==(only?K::storage:K::plain));
      for(uint32_t j=0;j<n;j++){
         auto &e=entries[j];auto *dst=old.data()+e.dst_offset;
         auto *p=reinterpret_cast<const char*>(src.data())+e.src_offset;
         for(uint32_t k=0;k<e.descriptor_count;k++){
            encode(e.descriptor_type,dst,p);dst+=e.dst_stride;p+=e.src_stride;
         }
      }
      tu_r8_encode_single(entries.data(),n,fast.data(),src.data(),encode);
      assert(old==fast);
      auto backup=entries[0];
      entries[0].descriptor_count=2;assert(classify(entries.data(),n)==K::generic);entries[0]=backup;
      entries[0].descriptor_count=0;assert(classify(entries.data(),n)==K::generic);entries[0]=backup;
      entries[0].immutable_samplers=&n;assert(classify(entries.data(),n)==K::generic);entries[0]=backup;
      entries[0].copy_immutable_samplers=true;assert(classify(entries.data(),n)==K::generic);entries[0]=backup;
      for(auto t:{Dynamic,Inline,Accel}){entries[0].descriptor_type=t;assert(classify(entries.data(),n)==K::generic);}
   }
   assert(classify(entries.data(),0)==K::generic);
   std::puts("R8: 20000 ordered template traversal comparisons, arrays/immutable/unsupported fallbacks passed");
}
