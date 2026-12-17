// SPDX-License-Identifier: MIT
// Synthetic request/ack benchmark. No Vulkan, kernel submit, fence or GPU.
#include "er11_release.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <thread>
#include <time.h>
#include <type_traits>

using Clock = std::chrono::steady_clock;
static uint64_t cpu_ns() {
   timespec t{};
   if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t)) std::abort();
   return uint64_t(t.tv_sec) * 1000000000 + t.tv_nsec;
}
struct History {
   std::atomic<unsigned> refs{0};
   std::atomic<uint64_t> last{0};
};
struct State {
   std::mutex allocator;
   History history[32];
   uint64_t released = 0, total = 0;
};
struct Handle {
   History *h;
   void put(uint64_t now) {
      auto *p = h;
      h = nullptr;
      if (p) er11_history_put(p->last, p->refs, now);
   }
   ~Handle() {
      if (!h) return;
      h->last.store(Clock::now().time_since_epoch().count(), std::memory_order_relaxed);
      if (!h->refs.fetch_sub(1, std::memory_order_release)) std::abort();
   }
};
struct Entry {
   Handle history;
   State &state;
   unsigned id;
   bool owner;
   char payload[64];
   Entry(State &s, unsigned i) : history{&s.history[i % 32]}, state(s), id(i), owner(i % 8 == 0) {
      state.history[i % 32].refs.fetch_add(1, std::memory_order_relaxed);
   }
   Entry(const Entry &) = delete;
   bool owns_memory() const { return owner; }
   void release_locked() {
      if (!owner) return;
      owner = false;
      ++state.released;
      state.total += id + 1;
   }
   ~Entry() {
      if (owner) {
         std::scoped_lock lock(state.allocator);
         release_locked();
      }
   }
};

template<unsigned Mode> struct Batch {
   bool active = false;
   State &state;
   std::conditional_t<(Mode != 0), er11_entries<Entry>, std::vector<std::unique_ptr<Entry>>> entries;
   Batch(State &s, unsigned n) : state(s) {
      for (unsigned i = 0; i < n; ++i) {
         if constexpr (Mode != 0) entries.add(s, i);
         else entries.emplace_back(std::make_unique<Entry>(s, i));
      }
   }
   ~Batch() {
      if constexpr (Mode != 0) {
         if (entries.size() > 1) er11_release_owners(entries, state.allocator);
      }
      if constexpr (Mode >= 2)
         er11_drop_history(entries, [] { return Clock::now().time_since_epoch().count(); });
   }
};

struct Timings { double cpu, elapsed; uint64_t checksum; };
template<unsigned Mode> static Timings run(unsigned n, unsigned loops) {
   std::mutex mutex;
   std::condition_variable cv;
   State s;
   std::mutex submission;
   unsigned request = 0, ack = 0;
   constexpr unsigned warm = 64;
   uint64_t cpu = 0;
   std::thread worker([&] {
      for (unsigned j = 1; j <= warm + loops; ++j) {
         std::unique_lock lock(mutex);
         cv.wait(lock, [&] { return request == j; });
         lock.unlock();
         const auto start = cpu_ns();
         {
            auto batch = std::make_shared<Batch<Mode>>(s, n);
            if (batch->entries.size() != n || batch->entries[n-1]->id != n-1) std::abort();
            if constexpr (Mode == 3) {
               er12_retired<Batch<Mode>> retired;
               std::scoped_lock guard(submission);
               retired.take(batch);
               batch.reset();
            } else {
               std::scoped_lock guard(submission);
               batch.reset();
            }
         }
         if (j > warm) cpu += cpu_ns() - start;
         lock.lock();
         ack = j;
         lock.unlock();
         cv.notify_one();
      }
   });
   Clock::time_point begin;
   for (unsigned j = 1; j <= warm + loops; ++j) {
      if (j == warm + 1) begin = Clock::now();
      std::unique_lock lock(mutex);
      request = j;
      cv.notify_one();
      cv.wait(lock, [&] { return ack == j; });
   }
   const auto end = Clock::now();
   worker.join();
   const uint64_t owners = (n + 7) / 8;
   const uint64_t expected = owners * (warm + loops);
   if (s.released != expected || s.total != expected * (1 + 4 * (owners - 1))) std::abort();
   for (auto &h : s.history) if (h.refs.load()) std::abort();
   return {cpu / (1000. * loops), std::chrono::duration<double,std::micro>(end-begin).count()/loops, s.total};
}
int main(int argc, char **argv) {
   // Default control uses individual allocations.
   // --paged uses ER11 as the control.
   if (argc > 2 || (argc == 2 && std::strcmp(argv[1], "--paged"))) return 2;
   const bool paged = argc == 2;
   std::puts("n,round,first,loops,old_cpu_us,new_cpu_us,old_rtt_us,new_rtt_us,checksum");
   for (unsigned n : {1u,8u,32u,128u,256u}) {
      const unsigned loops = 2048;
      for (unsigned r = 0; r < 10; ++r) {
         Timings a, b;
         const auto base = paged ? run<2> : run<0>;
         if (r & 1) { b = run<3>(n,loops); a = base(n,loops); }
         else { a = base(n,loops); b = run<3>(n,loops); }
         if (a.checksum != b.checksum) return 1;
         std::printf("%u,%u,%s,%u,%.4f,%.4f,%.4f,%.4f,%llu\n",n,r+1,
                     r&1 ? "ER12" : (paged ? "ER11" : "individual"),loops,a.cpu,b.cpu,a.elapsed,b.elapsed,
                     static_cast<unsigned long long>(a.checksum));
      }
   }
}
