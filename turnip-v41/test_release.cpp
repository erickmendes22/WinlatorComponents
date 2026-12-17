// SPDX-License-Identifier: MIT
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <memory>
#include <random>
#include <vector>
#include "er11_release.h"

struct Guard {
   unsigned calls = 0;
   bool held = false;
   void lock() { assert(!held); held = true; ++calls; }
   void unlock() { assert(held); held = false; }
};
struct Item {
   unsigned owner;
   Guard *guard;
   std::vector<unsigned> *released;
   bool owns_memory() const { return owner!=0; }
   void release_locked() {
      assert(guard->held);
      if (!owner) return;
      released->push_back(owner);
      owner=0;
   }
   ~Item() { assert(!owner && !guard->held); }
};
struct Bench {
   unsigned owner;
   unsigned *counter;
   bool owns_memory() const { return owner!=0; }
   void release_locked() { *counter+=owner; owner=0; }
};

int main()
{
   std::mt19937 gen(7501);
   unsigned locks=0, refs=0;
   for (unsigned sample=0;sample<8192;++sample) {
      Guard g;
      std::vector<unsigned> ref,got;
      std::vector<std::unique_ptr<Item>> rows;
      for (unsigned k=0;k<(sample%257);++k) {
         bool own = sample%4==0 || (sample%4==1 && !(k%8)) || (sample%4==2 && (gen()&1));
         if (own) ref.push_back(k+1);
         rows.emplace_back(new Item{own?k+1:0,&g,&got});
      }
      er11_release_owners(rows,g);
      assert(got==ref && g.calls<=ref.size());
      unsigned n=g.calls;
      er11_release_owners(rows,g);
      assert(got==ref && g.calls==n && !g.held);
      locks+=g.calls; refs+=ref.size();
   }
   printf("PASS 8192 batches refs=%u locks=%u\n",refs,locks);
   for (unsigned stride : {1u,2u,8u}) {
      std::mutex mutex;
      unsigned total=0;
      std::vector<std::unique_ptr<Bench>> rows;
      for (unsigned i=0;i<128;++i) rows.emplace_back(new Bench{0,&total});
      auto run=[&](bool batch){
         const auto t0=std::chrono::steady_clock::now();
         for (unsigned k=0;k<8192;++k) {
            for (unsigned i=0;i<128;i+=stride) rows[i]->owner=k+1;
            if (batch) er11_release_owners(rows,mutex);
            else for (auto &p:rows) if(p->owns_memory()) {
               std::scoped_lock lock(mutex);
               p->release_locked();
            }
         }
         return std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-t0).count()/8192;
      };
      double a[11],b[11];
      for(unsigned k=0;k<11;++k) {
         if (k&1) { a[k]=run(false); b[k]=run(true); }
         else { b[k]=run(true); a[k]=run(false); }
      }
      std::sort(a,a+11); std::sort(b,b+11);
      printf("128 entries, owner stride %u, median ns single %.1f batched %.1f check %u\n",
             stride,a[5],b[5],total);
   }
}
