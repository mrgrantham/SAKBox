// MemoryStats.hpp - what an app's memory costs, measured before optimising
// anything (the user's: as message statistics are; Gregory, Game
// Engine Architecture 6.2 and 10.9). Two kinds of number:
//
// - Allocations, counted by the counting allocator (the library
//   //projects/scratchpadd/memory_stats:counting_allocator, which replaces
//   the global new and delete in an app that links it): how many and the
//   bytes in use, in all and for each padd, and the most each padd has had in
//   use (its peak: there's none in all, see PaddCounts). A padd's jobs run on
//   its own thread (or, for main-thread padds, one at a time on the main
//   one), and Base marks the thread with the padd while a job runs, so an
//   allocation is put down to the padd whose job made it ("(none)" outside
//   any job: start-up, the system's own threads).
// - The heap itself (heap()): how big it is, and how much is in use and
//   free, as the platform's allocator says (newlib's mallinfo on the DS and
//   3DS, the system's on desktops), to see how near an app is to a console's
//   memory and whether it's breaking up (free memory in many pieces).
//
// As with MessageStats, anything that wants the counts makes a Reader, each
// reader its own; counting is on while any reader exists, and with none an
// allocation costs one atomic load more than malloc. Without the counting
// allocator linked, linked() is false and the counts stay at 0 (heap()
// works either way).
//
//   MemoryStats::Reader reader;                       // counting from now
//   ...
//   MemoryStats::Snapshot recent = reader.take();     // since the last take
//   MemoryStats::Heap heap = MemoryStats::heap();     // the heap as it is
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <new>
#include <string>
#include <string_view>
#include <vector>

#if defined(__APPLE__)
#include <malloc/malloc.h>
#elif defined(__linux__) || defined(__NDS__) || defined(__3DS__)
#include <malloc.h>
#endif

namespace ScratchPadd::MemoryStats {

// Allocations and frees over some time, and the bytes in use
struct Counts {
  std::uint64_t allocations = 0;
  std::uint64_t frees = 0;
  std::uint64_t bytesAllocated = 0; // in those allocations
  // Bytes now: allocated and not freed while counting (memory from before
  // counting began, freed during it, makes it lower)
  std::int64_t inUse = 0;
};

struct PaddCounts {
  std::string name;
  Counts counts;
  // The most it had in use at once, since counting began. Only a padd's is
  // kept: padds reach theirs at different times, so the app's can't be made
  // from them, and counting it would have every thread's allocations wait on
  // one number (twice the cost with four threads allocating). How far the
  // heap has grown says about as much: heap()
  std::int64_t peak = 0;
};

// The heap as the platform's allocator reports it (known: false where it
// can't say, as on Windows)
struct Heap {
  bool known = false;
  std::size_t size = 0; // the heap's whole size so far
  std::size_t inUse = 0;
  std::size_t free = 0;       // in the heap, not yet given back
  std::size_t freeChunks = 0; // free memory in this many pieces (0 if not known)
  // How much more can be allocated: what's free in the heap and how far it
  // can still grow. Known on a DS (main memory runs out there); elsewhere
  // there's plenty, and it isn't counted
  bool roomKnown = false;
  std::size_t room = 0;
};

// Counts since a reader's last take(): in all, and for each padd that
// allocated (most allocations first)
struct Snapshot {
  Counts all;
  std::vector<PaddCounts> padds;
};

namespace Detail {
inline constexpr int kSlots = 64; // padds told apart (0: none; more share the last)

struct Slot {
  std::atomic<std::uint64_t> allocations{0}, frees{0}, bytesAllocated{0};
  std::atomic<std::int64_t> inUse{0}, peak{0};
};

struct State {
  std::atomic<int> readers{0};
  std::atomic<bool> linked{false};
  std::array<Slot, kSlots> slots;
  std::mutex namesLock;
  std::array<std::string, kSlots> names{};
  int named = 1; // slots given out (0 is "(none)")
};

// (made in place, not with new, which would come back here through the
// counting allocator; and never destroyed, as allocations come during exit)
inline State &state() {
  alignas(State) static unsigned char storage[sizeof(State)];
  static State *s = ::new (static_cast<void *>(storage)) State;
  return *s;
}

inline thread_local int currentSlot = 0;

// A heap budget's bytes left (HeapBudget), while one is on
struct Budget {
  std::atomic<bool> on{false};
  std::atomic<std::int64_t> left{0};
};
inline Budget &budget() {
  static Budget b; // (atomics only: made before main, without new)
  return b;
}

inline void raisePeak(Slot &slot, std::int64_t now) {
  std::int64_t peak = slot.peak.load(std::memory_order_relaxed);
  while (now > peak && !slot.peak.compare_exchange_weak(peak, now, std::memory_order_relaxed)) {
  }
}
} // namespace Detail

// Whether anything is reading (and so allocations are counted)
inline bool counting() { return Detail::state().readers.load(std::memory_order_relaxed) > 0; }
// Whether the counting allocator is in this app
inline bool linked() { return Detail::state().linked.load(std::memory_order_relaxed); }

// A padd's slot (given out the first time its name is asked for)
inline int slotFor(std::string_view name) {
  Detail::State &s = Detail::state();
  std::lock_guard lock(s.namesLock);
  for (int i = 1; i < s.named; ++i)
    if (s.names[static_cast<std::size_t>(i)] == name)
      return i;
  if (s.named == Detail::kSlots)
    return Detail::kSlots - 1; // (full: the rest share the last)
  s.names[static_cast<std::size_t>(s.named)] = std::string(name);
  return s.named++;
}

// While one is alive, this thread's allocations are the slot's (Base makes
// one around each of a padd's jobs)
class Owner {
public:
  explicit Owner(int slot) : before_(Detail::currentSlot) { Detail::currentSlot = slot; }
  ~Owner() { Detail::currentSlot = before_; }
  Owner(const Owner &) = delete;
  Owner &operator=(const Owner &) = delete;

private:
  int before_;
};

// The counting allocator's calls (it says it's linked once, at start)
inline void markLinked() { Detail::state().linked.store(true, std::memory_order_relaxed); }
// Whether `bytes` more fit the heap budget, if one is on (taken from it if
// so), and bytes freed given back to it
inline bool takeFromBudget(std::size_t bytes) {
  Detail::Budget &b = Detail::budget();
  if (!b.on.load(std::memory_order_relaxed))
    return true;
  const auto n = static_cast<std::int64_t>(bytes);
  if (b.left.fetch_sub(n, std::memory_order_relaxed) - n >= 0)
    return true;
  b.left.fetch_add(n, std::memory_order_relaxed);
  return false;
}
inline bool budgetOn() { return Detail::budget().on.load(std::memory_order_relaxed); }

// The last allocation the heap couldn't give, in bytes (0: none), noted by
// the counting allocator before it fails it: what a debug build's last
// words report (DebugLog::LastWords)
inline std::atomic<std::size_t> &lastRefused() {
  static std::atomic<std::size_t> bytes{0}; // (an atomic: made before main, without new)
  return bytes;
}
// ...and where it was asked for: the return addresses of the calls that
// asked, the innermost first (a debug build's: the counting allocator
// notes them; for addr2line with the program's ELF)
struct RefusedAt {
  std::array<std::uintptr_t, 12> calls{};
  std::size_t n = 0;
};
inline RefusedAt &lastRefusedAt() {
  static RefusedAt at; // (plain data: made before main, without new)
  return at;
}
inline void refused(std::size_t bytes) { lastRefused().store(bytes, std::memory_order_relaxed); }
inline void giveToBudget(std::size_t bytes) {
  Detail::Budget &b = Detail::budget();
  if (b.on.load(std::memory_order_relaxed))
    b.left.fetch_add(static_cast<std::int64_t>(bytes), std::memory_order_relaxed);
}

// A heap budget, for tests: while one is alive, the program may allocate at
// most `bytes` more (frees give back, memory from before it too), and an
// allocation past it fails as it would on a console that's run out
// (operator new throws std::bad_alloc), so code meant for a DS's few
// hundred KB can be held to its share on a desktop. Needs the counting
// allocator linked (linked()); one at a time.
//
//   MemoryStats::HeapBudget budget(112 * 1024);
//   picture.setZoom(2);  ...   // past it: std::bad_alloc
class HeapBudget {
public:
  explicit HeapBudget(std::size_t bytes) {
    Detail::budget().left.store(static_cast<std::int64_t>(bytes), std::memory_order_relaxed);
    Detail::budget().on.store(true, std::memory_order_relaxed);
  }
  ~HeapBudget() { Detail::budget().on.store(false, std::memory_order_relaxed); }
  HeapBudget(const HeapBudget &) = delete;
  HeapBudget &operator=(const HeapBudget &) = delete;
  // What's left of it
  static std::int64_t left() { return Detail::budget().left.load(std::memory_order_relaxed); }
};
inline void allocated(std::size_t bytes) {
  if (!counting())
    return;
  Detail::Slot &slot = Detail::state().slots[static_cast<std::size_t>(Detail::currentSlot)];
  slot.allocations.fetch_add(1, std::memory_order_relaxed);
  slot.bytesAllocated.fetch_add(bytes, std::memory_order_relaxed);
  const std::int64_t now =
      slot.inUse.fetch_add(static_cast<std::int64_t>(bytes), std::memory_order_relaxed) +
      static_cast<std::int64_t>(bytes);
  Detail::raisePeak(slot, now);
}
inline void freed(std::size_t bytes) {
  if (!counting())
    return;
  // (a free counts against the thread's padd, not whoever allocated it: in
  // use is net per padd, and exact in all)
  Detail::Slot &slot = Detail::state().slots[static_cast<std::size_t>(Detail::currentSlot)];
  slot.frees.fetch_add(1, std::memory_order_relaxed);
  slot.inUse.fetch_sub(static_cast<std::int64_t>(bytes), std::memory_order_relaxed);
}

// Counts from when it's made, and since each take()
class Reader {
public:
  Reader() {
    Detail::state().readers.fetch_add(1, std::memory_order_relaxed);
    taken_ = totals();
  }
  ~Reader() { Detail::state().readers.fetch_sub(1, std::memory_order_relaxed); }
  Reader(const Reader &) = delete;
  Reader &operator=(const Reader &) = delete;

  Snapshot take() {
    const std::array<Counts, Detail::kSlots> now = totals();
    Snapshot out;
    for (int i = 0; i < Detail::kSlots; ++i) {
      const Counts &a = now[static_cast<std::size_t>(i)], &b = taken_[static_cast<std::size_t>(i)];
      const Counts d{a.allocations - b.allocations, a.frees - b.frees,
                     a.bytesAllocated - b.bytesAllocated, a.inUse};
      out.all.allocations += d.allocations;
      out.all.frees += d.frees;
      out.all.bytesAllocated += d.bytesAllocated;
      out.all.inUse += d.inUse;
      if (d.allocations == 0 && d.frees == 0)
        continue;
      out.padds.push_back({nameOf(i), d,
                           Detail::state().slots[static_cast<std::size_t>(i)].peak.load(
                               std::memory_order_relaxed)});
    }
    std::sort(out.padds.begin(), out.padds.end(), [](const PaddCounts &x, const PaddCounts &y) {
      return x.counts.allocations > y.counts.allocations;
    });
    taken_ = now;
    return out;
  }

private:
  static std::string nameOf(int slot) {
    if (slot == 0)
      return "(none)";
    Detail::State &s = Detail::state();
    std::lock_guard lock(s.namesLock);
    return s.names[static_cast<std::size_t>(slot)];
  }
  static std::array<Counts, Detail::kSlots> totals() {
    std::array<Counts, Detail::kSlots> out{};
    for (int i = 0; i < Detail::kSlots; ++i) {
      const Detail::Slot &slot = Detail::state().slots[static_cast<std::size_t>(i)];
      out[static_cast<std::size_t>(i)] = {slot.allocations.load(std::memory_order_relaxed),
                                          slot.frees.load(std::memory_order_relaxed),
                                          slot.bytesAllocated.load(std::memory_order_relaxed),
                                          slot.inUse.load(std::memory_order_relaxed)};
    }
    return out;
  }
  std::array<Counts, Detail::kSlots> taken_{};
};

#if defined(__NDS__)
namespace Detail {
// libnds (nds/system.h), declared here so this header needn't include it
extern "C" unsigned char *getHeapEnd();
extern "C" unsigned char *getHeapLimit();
inline const unsigned char *heapEnd() { return getHeapEnd(); }
inline const unsigned char *heapLimit() { return getHeapLimit(); }
} // namespace Detail
#endif

// The heap now, as the platform's allocator says
inline Heap heap() {
  Heap out;
#if defined(__APPLE__)
  malloc_statistics_t stats{};
  malloc_zone_statistics(nullptr, &stats);
  out.known = true;
  out.size = stats.size_allocated;
  out.inUse = stats.size_in_use;
  out.free =
      stats.size_allocated > stats.size_in_use ? stats.size_allocated - stats.size_in_use : 0;
#elif defined(__linux__) && defined(__GLIBC__)
  const struct mallinfo2 info = mallinfo2();
  out.known = true;
  out.size = info.arena + info.hblkhd;
  out.inUse = info.uordblks + info.hblkhd;
  out.free = info.fordblks;
  out.freeChunks = info.ordblks;
#elif defined(__NDS__) || defined(__3DS__)
  const struct mallinfo info = mallinfo(); // (newlib)
  out.known = true;
  out.size = static_cast<std::size_t>(info.arena);
  out.inUse = static_cast<std::size_t>(info.uordblks);
  out.free = static_cast<std::size_t>(info.fordblks);
  out.freeChunks = static_cast<std::size_t>(info.ordblks);
#if defined(__NDS__)
  // (libnds: the heap's end now, and the most it can grow to)
  const auto *end = Detail::heapEnd(), *limit = Detail::heapLimit();
  out.roomKnown = true;
  out.room = out.free + (limit > end ? static_cast<std::size_t>(limit - end) : 0);
#endif
#endif
  return out;
}

} // namespace ScratchPadd::MemoryStats
