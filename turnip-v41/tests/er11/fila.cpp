// SPDX-License-Identifier: MIT
// CPU handoff microbenchmark. The signals here do not model Vulkan GPU completion.
#include "er11_pool.h"
#include "er11_release.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <ctime>
#include <thread>
using ns=std::chrono::nanoseconds;
using timer=std::chrono::steady_clock;
static uint64_t cpu_clock() {
   timespec t{};
   int ret=clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t);
   assert(!ret);
   return uint64_t(t.tv_sec)*1000000000+t.tv_nsec;
}
struct CountingMutex {
   std::mutex m;
   uint64_t calls=0;
   void lock(){m.lock();++calls;}
   void unlock(){m.unlock();}
};
struct History {
   std::atomic<uint64_t> time{0};
   std::atomic<unsigned> refs{0};
};
struct Handle {
   History *h;
   void put(uint64_t now) {
      auto *p = h;
      h = nullptr;
      if (p) er11_history_put(p->time, p->refs, now);
   }
   ~Handle() {
      if (!h) return;
      h->time.store(timer::now().time_since_epoch().count(), std::memory_order_relaxed);
      const unsigned before = h->refs.fetch_sub(1, std::memory_order_release);
      assert(before);
   }
};
struct Entry {
   Handle history;
   uint64_t va;
   uint8_t *ptr;
   unsigned owner;
   unsigned *live;
   unsigned char pending[40];
   Entry(History *h, uint64_t va, uint8_t *p, unsigned n, unsigned *live)
      : history{h},va(va),ptr(p),owner(n),live(live) {
      h->refs.fetch_add(1,std::memory_order_relaxed);
   }
   bool owns_memory() const {return owner!=0;}
   void release_locked(){if (owner){assert(*live>=owner);*live-=owner;owner=0;}}
   ~Entry(){
      assert(!owner);
   }
};
struct Test {
   static constexpr unsigned stride=64;
   alignas(64) uint8_t arena[(256+8)*stride]{};
   CountingMutex mutex;
   History hist[32];
   template <bool changed> uint64_t batch(unsigned count, unsigned seq) {
      using baseline=std::vector<std::unique_ptr<Entry>>;
      using paged=er11_entries<Entry>;
      std::conditional_t<changed,paged,baseline> rows;
      er11_rp_pool pool;
      unsigned next=0,live=0;
      for (unsigned i=0;i<count;i++){
         uint64_t va=0;
         uint8_t *ptr=nullptr;
         unsigned own=0;
         if(!changed || !pool.take(va,ptr,stride)){
            const std::scoped_lock guard(mutex);
            own=changed?pool.slots():1u;
            ptr=arena+next*stride;
            va=0x100000000ull+next*stride;
            next+=own;
            live+=own;
            assert(next<=count+7);
            if(changed)pool.seed(va,ptr,stride,own);
         }
         assert(ptr==arena+i*stride && va==0x100000000ull+i*stride);
         std::fill_n(ptr,stride,uint8_t(i+seq));
         if constexpr(changed)rows.add(hist+i%32,va,ptr,own,&live);
         else rows.emplace_back(std::make_unique<Entry>(hist+i%32,va,ptr,own,&live));
      }
      uint64_t hash=0;
      for(unsigned i=0;i<count;i++)
         hash=hash*131u+(rows[i]->ptr[seq%stride]^rows[i]->va);
      if constexpr(changed) {
         if (rows.size()>1) er11_release_owners(rows,mutex);
         else if (!rows.empty() && rows[0]->owns_memory()) {
            const std::scoped_lock guard(mutex);
            rows[0]->release_locked();
         }
         er11_drop_history(rows, [] { return timer::now().time_since_epoch().count(); });
      }
      else for(auto &e:rows) {std::scoped_lock guard(mutex);e->release_locked();}
      assert(!live);
      return hash;
   }
};
int main() {
   Test test;
   std::mutex m;
   std::condition_variable cv;
   bool pending=false,stop=false,changed=false;
   unsigned size=0,seed=0;
   uint64_t cpu=0,hash=0;
   std::thread worker([&] {
      std::unique_lock lock(m);
      for(;;){
         cv.wait(lock,[&]{return pending || stop;});
         if(stop)break;
         lock.unlock();
         uint64_t start=cpu_clock();
         hash=changed?test.batch<true>(size,seed):test.batch<false>(size,seed);
         cpu+=cpu_clock()-start;
         lock.lock();
         pending=false;
         cv.notify_one();
      }
   });
   std::puts("entries,round,mode,worker_cpu_ns,roundtrip_ns,locks_per_batch");
   for(unsigned n:{1u,8u,32u,128u,256u}) {
      for(int rep=-1;rep<15;rep++){
         std::array<uint64_t,256> checks{};
         for (unsigned k=0;k<2;k++){
            std::unique_lock lock(m);
            size=n;
            changed=bool((rep+1+k)%2);
            test.mutex.calls=cpu=0;
            const auto t0=timer::now();
            for (unsigned j=0;j<checks.size();j++){
               seed=j+31*(rep+1);
               pending=true;
               cv.notify_one();
               cv.wait(lock,[&]{return !pending;});
               if(k==0)checks[j]=hash;
               else assert(checks[j]==hash);
            }
            double elapsed=std::chrono::duration<double,std::nano>(timer::now()-t0).count();
            for(auto &h:test.hist)assert(h.refs.load()==0);
            if(rep>=0)std::printf("%u,%d,%s,%.2f,%.2f,%.2f\n",n,rep,changed?"ER11":"ER8",
               double(cpu)/checks.size(),elapsed/checks.size(),double(test.mutex.calls)/checks.size());
         }
      }
   }
   {std::scoped_lock lock(m);stop=true;cv.notify_one();}
   worker.join();
}
