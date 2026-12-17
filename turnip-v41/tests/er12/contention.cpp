// SPDX-License-Identifier: MIT
// g++ -std=c++17 -O2 -pthread -Iturnip-v41 contention.cpp -o contention
// Use a barrier, not wall time. Hold the allocator and inspect the submission
// mutex exactly as the completed batch begins the allocator acquisition.
#include "er11_release.h"
#include <thread>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>

struct Allocator {
   std::mutex m, event;
   std::condition_variable cv;
   int blocked=0, iteration=0;
   void lock() {
      {
         std::lock_guard l(event);
         blocked=iteration;
      }
      cv.notify_one();
      m.lock();
   }
   void unlock() { m.unlock(); }
};
struct Entry {
   bool owner;
   int *released;
   bool owns_memory() const { return owner; }
   Entry(unsigned i,int *count) : owner(i%8==0), released(count) {}
   void release_locked() {
      if(owner) { owner=false; ++*released; }
   }
   ~Entry() { assert(!owner); }
};
struct Batch {
   Allocator &allocator;
   bool active=true;
   er11_entries<Entry> entries;
   Batch(Allocator &a,int *r):allocator(a){
      for(unsigned i=0;i<128;++i)entries.add(i,r);
   }
   ~Batch(){
      assert(!active);
      er11_release_owners(entries,allocator);
   }
};
template<bool deferred> static void test() {
   int released=0, free_count=0, started=0, done=0;
   constexpr int cycles=4000;
   std::mutex submit, state;
   std::condition_variable cv;
   Allocator allocator;
   std::thread worker([&]{
      for(int i=1;i<=cycles;++i){
         std::unique_lock l(state);
         cv.wait(l,[&]{return started==i;});
         l.unlock();
         {
            auto b=std::make_shared<Batch>(allocator,&released);
            er12_retired<Batch> retired;
            std::lock_guard guard(submit);
            b->active=false;
            if constexpr(deferred) retired.take(b);
            b.reset();
         }
         l.lock();
         done=i;
         l.unlock();
         cv.notify_one();
      }
   });
   for(int i=1;i<=cycles;++i){
      std::unique_lock a(allocator.m);
      {
         std::lock_guard l(state);
         allocator.iteration=i;
         started=i;
      }
      cv.notify_one();
      {
         std::unique_lock e(allocator.event);
         allocator.cv.wait(e,[&]{return allocator.blocked==i;});
      }
      if(submit.try_lock()){
         ++free_count;
         submit.unlock();
      }
      a.unlock();
      std::unique_lock l(state);
      cv.wait(l,[&]{return done==i;});
   }
   worker.join();
   assert(released==cycles*16);
   if(!deferred)assert(!free_count);
   if(deferred && !free_count)std::abort();
   std::printf("ER%d available=%d/%d releases=%d\n",deferred?12:11,free_count,cycles,released);
}
int main(){
   test<false>();
   test<true>();
}
