// SPDX-License-Identifier: MIT
#include "er11_release.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <deque>

using Clock = std::chrono::steady_clock;
static std::mutex allocator, submit;
static unsigned freed, released;
struct Entry {
   bool owner = true;
   bool owns_memory() const { return owner; }
   void release_locked() { assert(owner); owner = false; ++released; }
   ~Entry() { assert(!owner); }
};
struct Batch {
   er11_entries<Entry> entries;
   bool active = true;
   explicit Batch(unsigned n) {
      for (unsigned i = 0; i < n; ++i) entries.add();
   }
   ~Batch() {
      assert(!active);
      er11_release_owners(entries, allocator);
      ++freed;
   }
};
using Ref = std::shared_ptr<Batch>;
static void lifetime(bool error) {
   freed = released = 0;
   std::deque<Ref> fifo;
   for (int i = 0; i < 12; ++i)
      fifo.push_back(std::make_shared<Batch>(i == 0 ? 7 : 16));
   Ref reusable = fifo[1];
   auto submit_once = [&] {
      er12_retired<Batch> retired;
      std::lock_guard guard(submit);
      // Last item is still waiting on its fence.
      while (fifo.size() > 1) {
         auto &front = fifo.front();
         front->active = false;
         retired.take(front);
         fifo.pop_front();
      }
      assert(freed == 2 && released == 23); // small and overflow
      if (error) return -1;
      return 0;
   };
   int rc = submit_once();
   assert(rc == (error ? -1 : 0));
   assert(freed == 10 && released == 151 && fifo.front()->active);
   reusable.reset();
   assert(freed == 11);
   fifo.front()->active = false;
   fifo.pop_front();
   assert(freed == 12 && released == 183);
}
struct Sample { long locked, total; };
template <bool park> static Sample run(unsigned n) {
   auto b = std::make_shared<Batch>(n);
   auto start = Clock::now();
   Clock::time_point unlocked;
   {
      if constexpr (park) {
         er12_retired<Batch> retired;
         submit.lock();
         b->active = false;
         retired.take(b);
         b.reset();
         submit.unlock();
         unlocked = Clock::now();
      } else {
         submit.lock();
         b->active = false;
         b.reset();
         submit.unlock();
         unlocked = Clock::now();
      }
   }
   using namespace std::chrono;
   return {duration_cast<nanoseconds>(unlocked-start).count(),
           duration_cast<nanoseconds>(Clock::now()-start).count()};
}
int main() {
   lifetime(false);
   lifetime(true);
   puts("entries,park,lock_median_ns,lock_p99_ns,total_median_ns,total_p99_ns");
   for (unsigned n : {1u, 8u, 32u, 128u, 256u}) {
      std::vector<long> lock[2], total[2];
      for (unsigned i = 0; i < 11000; ++i)
         for (unsigned j : {i%2, 1-i%2}) {
            auto s = j ? run<true>(n) : run<false>(n);
            if (i < 1000) continue;
            lock[j].push_back(s.locked);
            total[j].push_back(s.total);
         }
      for (int j = 0; j <= 1; ++j) {
         std::sort(lock[j].begin(), lock[j].end());
         std::sort(total[j].begin(), total[j].end());
         printf("%u,%d,%ld,%ld,%ld,%ld\n",n,j,lock[j][4999],lock[j][9899],
                total[j][4999],total[j][9899]);
      }
   }
}
