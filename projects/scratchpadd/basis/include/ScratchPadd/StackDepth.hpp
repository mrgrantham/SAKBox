#pragma once

// StackDepth.hpp - how deep each thread's stack has gone, measured. A
// stack's unused part is painted with a pattern when its thread starts; the
// pattern still there later, counted up from the stack's far end, is what
// the thread hasn't used yet (Gregory 10.9: measure before optimising).
//
//   StackDepth::paintThisThread("TablePadd"); // first thing on the thread
//   for (const StackDepth::Reading &r : StackDepth::readAll())
//     log("{} used {} of {} bytes", r.name, r.deepest, r.bytes);
//
// Only a DS's threads are painted (paintThisThread does nothing elsewhere):
// calico's threads have fixed stacks with no guard, so a thread going past
// its end writes over whatever lies below, where a desktop's stacks are
// large and guarded. A DS app does it in a debug build (SAKBOX_DEBUG), with
// its memory readout logging the depths. paint() and read() work on any
// memory, for the tests.

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

#if defined(__NDS__)
#include <calico.h>

// (the linker's: the end of DTCM's .bss, and the main thread's stack top)
extern "C" char __dtcm_bss_end[], __sp_usr[];
#endif

namespace ScratchPadd::StackDepth {

// A painted stack: its lowest word (the far end: stacks grow down) and size
struct Stack {
  const char *name = nullptr;
  const std::uint32_t *bottom = nullptr;
  std::size_t bytes = 0;
};

// A stack's depth so far: the most of it ever used
struct Reading {
  const char *name = nullptr;
  std::size_t bytes = 0;
  std::size_t deepest = 0;
};

inline constexpr std::uint32_t kPaint = 0x5AC5AC5Au;

// The stack below this many bytes under the painting function's frame is
// painted: what lies between is in use, by the painting itself
inline constexpr std::size_t kLeftUnpainted = 256;

// The most stacks remembered (each padd's thread, and the main thread)
inline constexpr std::size_t kMaxStacks = 12;

namespace Detail {
inline std::array<Stack, kMaxStacks> stacks{};
inline std::atomic<std::size_t> count{0};
} // namespace Detail

// Paints `words` words from `bottom`
inline void paint(std::uint32_t *bottom, std::size_t words) {
  for (std::size_t i = 0; i < words; ++i)
    bottom[i] = kPaint;
}

// The stack's depth so far: its size less the paint still at its far end
inline Reading read(const Stack &stack) {
  const std::size_t words = stack.bytes / sizeof(std::uint32_t);
  std::size_t untouched = 0;
  while (untouched < words && stack.bottom[untouched] == kPaint)
    ++untouched;
  return {stack.name, stack.bytes, stack.bytes - untouched * sizeof(std::uint32_t)};
}

// Remembers `stack` for readAll() (dropped past kMaxStacks)
inline void remember(const Stack &stack) {
  const std::size_t at = Detail::count.load();
  if (at >= kMaxStacks)
    return;
  Detail::stacks[at] = stack;
  Detail::count.store(at + 1);
}

// Every remembered stack's depth so far
inline std::array<Reading, kMaxStacks> readAll(std::size_t &n) {
  std::array<Reading, kMaxStacks> out{};
  n = Detail::count.load();
  for (std::size_t i = 0; i < n; ++i)
    out[i] = read(Detail::stacks[i]);
  return out;
}

#if defined(__NDS__)
// calico's threads made through pthreads (std::thread): one allocation
// holding the thread's record (112 bytes, calico's Thread first), its
// thread-local storage, then its stack, 8 KB when not given (calico's
// __syscall_thread_create; std::thread gives none). The main thread's stack
// is the rest of DTCM, from the end of its .bss to __sp_usr.
inline constexpr std::size_t kPthreadRecord = 112;
inline constexpr std::size_t kPthreadStack = 8 * 1024;
#endif

// Paints the calling thread's stack below where it is now and remembers it
// as `name`; a DS's main thread (isMain) or a padd's thread. Elsewhere,
// nothing.
[[gnu::noinline]] inline void paintThisThread(const char *name, bool isMain = false) {
#if defined(__NDS__)
  std::uint32_t *bottom, *top;
  if (isMain) {
    bottom = reinterpret_cast<std::uint32_t *>(__dtcm_bss_end);
    top = reinterpret_cast<std::uint32_t *>(__sp_usr);
  } else {
    char *record = reinterpret_cast<char *>(threadGetSelf());
    bottom =
        reinterpret_cast<std::uint32_t *>(record + kPthreadRecord + threadGetLocalStorageSize());
    top = bottom + kPthreadStack / sizeof(std::uint32_t);
  }
  auto *here = static_cast<std::uint32_t *>(__builtin_frame_address(0));
  // (a stack not where it was expected, or too little of it left: left alone)
  if (here > top || here < bottom + kLeftUnpainted / sizeof(std::uint32_t))
    return;
  const std::size_t words =
      static_cast<std::size_t>(here - bottom) - kLeftUnpainted / sizeof(std::uint32_t);
  paint(bottom, words);
  remember({name, bottom, static_cast<std::size_t>(top - bottom) * sizeof(std::uint32_t)});
#else
  (void)name;
  (void)isMain;
#endif
}

} // namespace ScratchPadd::StackDepth
