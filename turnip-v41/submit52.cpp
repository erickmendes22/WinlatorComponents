// SPDX-License-Identifier: MIT
#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
struct Cmd {uint64_t offset,addr,size;uint32_t flags,id;};
template<unsigned n> struct Batch {Cmd *p;unsigned cap,used;Cmd data[n];};
template<unsigned n> __attribute__((noinline)) uint64_t batch(unsigned first,unsigned extra,unsigned &alloc) {
 auto *b=static_cast<Batch<n>*>(calloc(1,sizeof(Batch<n>)));
 assert(b);
 b->p=b->data;b->cap=n;
 for(unsigned count:{first,extra}){
   if(count+b->used>b->cap) {
     unsigned cap=std::max(2*b->cap,count+b->used);
     if(b->p==b->data){
       b->p=static_cast<Cmd*>(malloc(sizeof(Cmd)*cap));assert(b->p);
       memcpy(b->p,b->data,sizeof(Cmd)*b->used);
     }else{b->p=static_cast<Cmd*>(realloc(b->p,sizeof(Cmd)*cap));assert(b->p);}
     b->cap=cap;alloc++;
   }
   for(unsigned j=0;j<count;j++) {
     unsigned x=b->used++;
     b->p[x]={0,128ull*x+32,128,1,x};
   }
 }
 uint64_t sum=0;
 for(unsigned j=0;j<b->used;j++)sum=sum*17+b->p[j].addr+b->p[j].id;
 if(b->p!=b->data)free(b->p);
 free(b);return sum;
}
int main(){
 for(unsigned i=0;i<257;i++)for(unsigned j=0;j<8;j++){
  unsigned a=0,b=0;assert(batch<8>(i,j,a)==batch<16>(i,j,b));assert(b<=a);
 }
 for(unsigned i:{1,4,7,8,10,15,16,32,80}){
  std::array<double,13>d{};
  for(unsigned r=0;r<d.size();r++)for(unsigned k=0;k<2;k++){
   bool old=(k+r)%2;
   unsigned cnt=0;volatile uint64_t hash=0;
   auto start=std::chrono::steady_clock::now();
   for(int j=0;j<12000;j++)hash=hash+(old?batch<8>(i,1,cnt):batch<16>(i,1,cnt));
   d[r]+=(old?1:-1)*std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-start).count()/12000;
  }
  std::sort(d.begin(),d.end());printf("%u+1 commands per submit, delta ns %.1f\n",i,d[6]);
 }
}
