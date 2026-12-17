// SPDX-License-Identifier: MIT
#pragma once
#include <mutex>

// Called only when the entire batch is destroyed. Keep history handles,
// unique_ptr destructors and CPU heap operations out of the allocator lock.
// Limit the critical section to 16 owned references even on large frames.
template <class Entries, class Mutex>
static inline void
er11_release_owners(Entries &entries, Mutex &mutex)
{
   auto it = entries.begin();
   const auto end = entries.end();
   while (it != end) {
      while (it != end && !(*it)->owns_memory())
         ++it;
      if (it == end)
         break;
      std::scoped_lock guard(mutex);
      unsigned count = 0;
      do {
         (*it)->release_locked();
         ++it;
      } while (it != end && ++count < 16);
   }
}
