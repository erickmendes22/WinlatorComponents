// SPDX-License-Identifier: MIT
#include <algorithm>
#include <cassert>
#include <chrono>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <random>
#include <vector>
#include <thread>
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

struct HistoryTest {
   std::atomic<unsigned> refs{0};
   std::atomic<uint64_t> last_use{0};
};
struct StableEntry {
   unsigned id;
   unsigned owner;
   HistoryTest *history;
   unsigned *total;
   unsigned char payload[64];
   StableEntry(unsigned id, unsigned owner, HistoryTest *history, unsigned *total)
      : id(id), owner(owner), history(history), total(total) {
      history->refs.fetch_add(1,std::memory_order_relaxed);
   }
   StableEntry(const StableEntry &) = delete;
   StableEntry(StableEntry &&) = delete;
   bool owns_memory() const { return owner!=0; }
   void release_locked() { *total+=owner; owner=0; }
   ~StableEntry() {
      assert(!owns_memory());
      history->last_use.store(std::chrono::steady_clock::now().time_since_epoch().count(),std::memory_order_relaxed);
      unsigned old=history->refs.fetch_sub(1,std::memory_order_release);
      assert(old!=0);
   }
};
static void check_entries()
{
   HistoryTest hist[32];
   unsigned count=0;
   std::mutex mutex;
   for (unsigned n=0;n<=513;++n) {
      auto batch=std::make_shared<er11_entries<StableEntry>>();
      auto retained=batch;
      std::vector<StableEntry *> ptrs;
      for (unsigned j=0;j<n;++j)
         ptrs.push_back(batch->add(j,unsigned(!(j%8)),&hist[j%32],&count));
      batch.reset();
      assert(retained->size()==n && retained->empty()==(n==0));
      for (unsigned j=0;j<n;++j)
         assert(ptrs[j]==(*retained)[j] && ptrs[j]->id==j);
      unsigned before=count;
      er11_release_owners(*retained,mutex);
      er11_release_owners(*retained,mutex);
      assert(count-before==(n+7)/8);
      retained.reset();
      for (auto &h:hist) assert(h.refs==0);
   }
   printf("PASS 514 retained batches, stable addresses and balanced history refs\n");
   using Clock=std::chrono::steady_clock;
   for (unsigned n:{1u,8u,32u,128u,256u}) {
      auto run=[&](bool pages) {
         unsigned sum=0;
         auto start=Clock::now();
         unsigned loops=65536/n;
         for (unsigned i=0;i<loops;++i) {
            if (pages) {
               er11_entries<StableEntry> items;
               for (unsigned j=0;j<n;++j)
                  items.add(j,unsigned(!(j%8)),&hist[j%32],&sum);
               er11_release_owners(items,mutex);
            } else {
               std::vector<std::unique_ptr<StableEntry>> items;
               for (unsigned j=0;j<n;++j)
                  items.emplace_back(std::make_unique<StableEntry>(j,unsigned(!(j%8)),&hist[j%32],&sum));
               er11_release_owners(items,mutex);
            }
         }
         const double elapsed=std::chrono::duration<double,std::nano>(Clock::now()-start).count();
         assert(sum==loops*((n+7)/8));
         return elapsed/loops;
      };
      double a[15],b[15];
      for (unsigned k=0;k<15;++k) {
         if (k&1) { a[k]=run(false); b[k]=run(true); }
         else { b[k]=run(true); a[k]=run(false); }
      }
      std::sort(a,a+15);std::sort(b,b+15);
      printf("Lifetime n=%u median ns per batch single-alloc %.1f paged %.1f\n",n,a[7],b[7]);
   }
}

static void check_history_clock()
{
   struct Handle {
      HistoryTest *h = nullptr;
      void put(uint64_t now) {
         auto *p = h;
         h = nullptr;
         if (p)
            er11_history_put(p->last_use, p->refs, now);
      }
      ~Handle() { put(10); }
   };
   struct Row { Handle history; };
   for (unsigned n = 0; n <= 513; ++n) {
      HistoryTest h[3];
      h[1].last_use = 200;
      unsigned calls = 0;
      {
         er11_entries<Row> rows;
         for (unsigned j = 0; j < n; ++j) {
            Row *row = rows.add();
            if (j % 5 == 0) continue;
            row->history.h = &h[j % 3];
            ++h[j % 3].refs;
         }
         er11_drop_history(rows, [&] { ++calls; return 100; });
         assert(calls == unsigned(n >= 8));
         if (n >= 8) {
            for (auto &v : h) assert(!v.refs);
            assert(h[0].last_use == 100 && h[2].last_use == 100);
         }
      }
      for (auto &v : h) assert(!v.refs);
      assert(h[1].last_use == 200);
   }
   HistoryTest concurrent;
   concurrent.refs = 4 * 8192;
   std::thread workers[4];
   for (unsigned i = 0; i < 4; ++i) {
      workers[i] = std::thread([&,i] {
         for (unsigned j = 0; j < 8192; ++j)
            er11_history_put(concurrent.last_use, concurrent.refs, 1 + 4*j + i);
      });
   }
   for (auto &w : workers) w.join();
   assert(!concurrent.refs && concurrent.last_use == 4 * 8192);
   printf("PASS 514 history batches and 32768 concurrent drops\n");
}

int main()
{
   check_history_clock();
   check_entries();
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
