// SPDX-License-Identifier: MIT
#pragma once
#include <cassert>
#include <atomic>
#include <cstdint>
#include <cstddef>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>
// Keep command-buffer pointers valid across growth without a heap
// allocation for every render pass. Destroy the objects normally, after
// releasing the suballocator lock, including the last incomplete page.
template <class Entry>
class er11_entries {
   static constexpr unsigned capacity = 8;
   struct page {
      std::optional<Entry> slots[capacity];
   };
   std::vector<std::unique_ptr<page>> pages;
   std::unique_ptr<Entry> first;
   size_t count = 0;
public:
   bool empty() const { return !count; }
   size_t size() const { return count; }
   Entry *operator[](size_t i) {
      assert(i < count);
      if (!i) return first.get();
      --i;
      return &*pages[i / capacity]->slots[i % capacity];
   }
   template <class... Args>
   Entry *add(Args&&... args) {
      if (!count) {
         first = std::make_unique<Entry>(std::forward<Args>(args)...);
         ++count;
         return first.get();
      }
      const size_t slot = (count - 1) % capacity;
      if (!slot)
         pages.emplace_back(std::unique_ptr<page>(new page));
      Entry &item = pages.back()->slots[slot].emplace(std::forward<Args>(args)...);
      ++count;
      return &item;
   }
};

// Called only when the entire batch is destroyed. Keep history handles,
// unique_ptr destructors and CPU heap operations out of the allocator lock.
// Limit the critical section to 16 owned references even on large frames.
template <class Entries, class Mutex>
static inline void
er11_release_owners(Entries &entries, Mutex &mutex)
{
   size_t i = 0;
   const size_t n = entries.size();
   while (i < n) {
      while (i < n && !entries[i]->owns_memory())
         ++i;
      if (i == n)
         break;
      std::scoped_lock guard(mutex);
      unsigned count = 0;
      do {
         entries[i++]->release_locked();
      } while (i < n && ++count < 16);
   }
}

// A batch may have been preempted after sampling its eviction time.
// Do not overwrite a newer timestamp from another batch. A relaxed
// atomic maximum is sufficient here. The release decrement protects
// the history lifetime, and must be the last access to the record.
static inline void
er11_history_put(std::atomic<uint64_t> &last, std::atomic<uint32_t> &refs,
                 uint64_t now)
{
   uint64_t observed = last.load(std::memory_order_relaxed);
   while (observed < now &&
          !last.compare_exchange_weak(observed, now, std::memory_order_relaxed)) {
   }
   const uint32_t before = refs.fetch_sub(1, std::memory_order_release);
   assert(before != 0);
   (void)before;
}

// Only for final destruction, outside the allocator lock. The clock
// feeds the history eviction policy. GPU events and query timestamps
// do not use this clock. Small batches retain the normal destructor.
template <class Entries, class Clock>
static inline void
er11_drop_history(Entries &entries, Clock clock)
{
   if (entries.size() < 8)
      return;
   const uint64_t now = clock();
   for (size_t i = 0; i < entries.size(); ++i)
      entries[i]->history.put(now);
}

// Bounded per-submit storage. Only move a final reference after the GPU
// fence, history processing and mark_inactive. A full array falls back to
// ordinary pop_front. No allocator, worker or new wait in the submit path.
template <class Batch>
class er12_retired {
   std::shared_ptr<Batch> held[8];
   unsigned count = 0;
public:
   void take(std::shared_ptr<Batch> &batch) {
      assert(batch && !batch->active);
      if (count < 8 && batch.use_count() == 1 && batch->entries.size() >= 8)
         held[count++] = std::move(batch);
   }
};
