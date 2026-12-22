// SPDX-License-Identifier: MIT
#pragma once
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <mutex>

// A8xx XML: PERF_UCHE_UBWC_{READ,WRITE}_BEATS. Device-wide counters.
// No raw register access. Respect denial and release partial allocations.
struct Gow55Traffic {
   std::mutex mutex;
   std::atomic<const void *> owner{nullptr};
   std::atomic<unsigned> submissions{0};
   int fd = -1;
   unsigned allocated = 0;
   unsigned long long prior[2]{};
   long long last = 0;

   void release() {
      while (allocated) {
         struct kgsl_perfcounter_put put{};
         put.groupid = KGSL_PERFCOUNTER_GROUP_UCHE;
         put.countable = 38 + --allocated;
         safe_ioctl(fd, IOCTL_KGSL_PERFCOUNTER_PUT, &put);
      }
      owner.store(nullptr);
      last = 0;
      fd = -1;
   }

   void begin(const void *dev, int handle) {
      std::lock_guard<std::mutex> guard(mutex);
      if (owner.load()) return;
      fd = handle;
      for (unsigned i=0; i<2; ++i) {
         struct kgsl_perfcounter_get get{};
         get.groupid = KGSL_PERFCOUNTER_GROUP_UCHE;
         get.countable = 38 + i;
         if (safe_ioctl(fd, IOCTL_KGSL_PERFCOUNTER_GET, &get)) {
            std::fprintf(stderr,"GOW55 UCHE unavailable get=%u errno=%d\n",38+i,errno);
            release();
            return;
         }
         ++allocated;
      }
      submissions.store(0);
      owner.store(dev);
      std::fprintf(stderr,"GOW55 UCHE active scope=device unit=beats\n");
   }
   void finish(const void *dev) {
      std::lock_guard<std::mutex> guard(mutex);
      if (owner.load()==dev) release();
   }
   void sample(const void *dev) {
      if (owner.load()!=dev || (submissions.fetch_add(1,std::memory_order_relaxed)&63u)) return;
      std::lock_guard<std::mutex> guard(mutex);
      if (owner.load()!=dev) return;
      using namespace std::chrono;
      const long long now=duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
      if (last && now-last<1000000) return;
      struct kgsl_perfcounter_read_group groups[2]{};
      for (unsigned i=0;i<2;++i) {
         groups[i].groupid=KGSL_PERFCOUNTER_GROUP_UCHE;
         groups[i].countable=38+i;
      }
      struct kgsl_perfcounter_read req{};
      req.reads=groups;
      req.count=2;
      if (safe_ioctl(fd, IOCTL_KGSL_PERFCOUNTER_READ, &req)) {
         std::fprintf(stderr,"GOW55 UCHE unavailable read errno=%d\n",errno);
         release();
         return;
      }
      const auto r=groups[0].value, w=groups[1].value;
      if (last && r>=prior[0] && w>=prior[1])
         std::fprintf(stderr,"GOW55 UCHE scope=device endUs=%lld dtUs=%lld ubwcReadBeats=%llu ubwcWriteBeats=%llu\n",
                      now,now-last,r-prior[0],w-prior[1]);
      else std::fprintf(stderr,"GOW55 UCHE baseline endUs=%lld\n",now);
      prior[0]=r;
      prior[1]=w;
      last=now;
   }
};
