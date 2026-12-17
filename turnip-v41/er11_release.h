// SPDX-License-Identifier: MIT
#pragma once
#include <cassert>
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
