#pragma once

// LastWords.hpp - a debug build's last words when the app is stopped by an
// error: why, logged, and on a DS shown on its bottom screen too, where it
// stays (the log is on the card, so read afterwards; the screen can be read
// at once, or captured from an emulator). In main, after the Session:
//
//   ScratchPadd::DebugLog::Session log;
//   const ScratchPadd::DebugLog::LastWords lastWords; // for the app's life
//
// - An exception nothing caught (std::terminate): what it was (a
//   std::bad_alloc is the heap run out), with the heap then and each
//   measured stack's depth (StackDepth). A padd's thread catches nothing,
//   so an exception thrown in a handler ends the app: on a DS, abort() then
//   switches it off (melonDS goes back to its start screen), saying nothing.
// - abort() for any other reason.
// - A DS's CPU exception (a data abort: a bad pointer, or a stack run past
//   its end into something else): libnds' own screen with the registers
//   (its guru meditation), which stays, where without it the DS stops
//   silently.
//
// Logging needs the heap, and the heap may be what ran out, so a little of
// it is kept back (kReserve) and let go first. Lines at critical level are
// written to the log at once (Session). On a DS the words then stay on the
// screen: this thread takes the highest priority and keeps the CPU, so no
// padd draws over them.

#include <ScratchPadd/Logger.hpp>
#include <ScratchPadd/MemoryStats.hpp>
#include <ScratchPadd/StackDepth.hpp>

#include <array>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <new>
#include <string>
#include <typeinfo>
#include <unwind.h>

#if defined(__NDS__)
#include <nds.h>
#endif

namespace ScratchPadd::DebugLog {

class LastWords {
public:
  // The heap kept back for the last words
  static constexpr std::size_t kReserve = 16 * 1024;

  LastWords() {
    reserve() = ::operator new(kReserve, std::nothrow);
    previousTerminate_ = std::set_terminate(&LastWords::terminated);
    previousAbort_ = std::signal(SIGABRT, &LastWords::aborted);
#if defined(__NDS__)
    defaultExceptionHandler();
#endif
  }
  ~LastWords() {
    std::set_terminate(previousTerminate_);
    std::signal(SIGABRT, previousAbort_);
    letGoOfReserve();
  }
  LastWords(const LastWords &) = delete;
  LastWords &operator=(const LastWords &) = delete;

  // The heap, and each measured stack's depth, in a line
  static std::string memoryNow() {
    const MemoryStats::Heap heap = MemoryStats::heap();
    std::string line = "heap " + std::to_string(heap.inUse / 1024) + "K used, " +
                       std::to_string(heap.free / 1024) + "K free in " +
                       std::to_string(heap.freeChunks) + " pieces";
    if (heap.roomKnown)
      line += ", room " + std::to_string(heap.room / 1024) + "K";
    if (const std::size_t refused = MemoryStats::lastRefused().load()) {
      line += "; refused " + std::to_string(refused) + " bytes";
      const MemoryStats::RefusedAt &at = MemoryStats::lastRefusedAt();
      if (at.n > 0)
        line += " at" + addresses(at.calls.data(), at.n);
    }
    std::size_t stacks = 0;
    const auto readings = StackDepth::readAll(stacks);
    for (std::size_t i = 0; i < stacks; ++i)
      line += std::string("; ") + readings[i].name + " stack " +
              std::to_string(readings[i].deepest) + "/" + std::to_string(readings[i].bytes);
    return line;
  }

  // Where the calling thread is: the return addresses of its calls, the
  // innermost first (for addr2line, with the program's ELF)
  static std::string callsHere() {
    struct Calls {
      std::array<std::uintptr_t, 24> at{};
      std::size_t n = 0;
    } calls;
    _Unwind_Backtrace(
        [](_Unwind_Context *context, void *out) {
          auto &calls = *static_cast<Calls *>(out);
          if (calls.n == calls.at.size())
            return _URC_END_OF_STACK;
          calls.at[calls.n++] = _Unwind_GetIP(context);
          return _URC_NO_REASON;
        },
        &calls);
    return addresses(calls.at.data(), calls.n);
  }

  // " 20287cc 2028ee8 ...": return addresses, for addr2line
  static std::string addresses(const std::uintptr_t *at, std::size_t n) {
    std::string line;
    for (std::size_t i = 0; i < n; ++i) {
      char address[12];
      std::snprintf(address, sizeof address, " %lx", static_cast<unsigned long>(at[i]));
      line += address;
    }
    return line;
  }

private:
  static void *&reserve() {
    static void *kept = nullptr;
    return kept;
  }
  static void letGoOfReserve() {
    ::operator delete(reserve());
    reserve() = nullptr;
  }

  // An exception nothing caught: what it was
  [[noreturn]] static void terminated() {
    letGoOfReserve();
    std::string what = "no exception";
    if (const std::exception_ptr thrown = std::current_exception()) {
      try {
        std::rethrow_exception(thrown);
      } catch (const std::exception &e) {
        what = std::string(typeid(e).name()) + ": " + e.what();
      } catch (...) {
        what = "not a std::exception";
      }
    }
    stop("std::terminate, an exception nothing caught (" + what + ")");
    std::abort();
  }

  static void aborted(int) {
    letGoOfReserve();
    stop("abort()");
  }

  // Logs why, then on a DS shows it and keeps the CPU; elsewhere returns to
  // abort as before
  static void stop(const std::string &why) {
    static bool stopping = false; // (once: abort() follows terminate)
    if (stopping)
      return;
    stopping = true;
    const std::string memory = memoryNow(), calls = callsHere();
    PADDLOG(spdlog::level::critical, "Stopping: {}; {}; calls{}", why, memory, calls);
#if defined(__NDS__)
    threadSetPrio(threadGetSelf(), THREAD_MAX_PRIO);
    consoleDemoInit(); // (the bottom screen, as text)
    std::printf("Stopping:\n%s\n\n%s\n\ncalls%s\n", why.c_str(), memory.c_str(), calls.c_str());
    for (;;) {
    }
#endif
  }

  std::terminate_handler previousTerminate_ = nullptr;
  void (*previousAbort_)(int) = nullptr;
};

} // namespace ScratchPadd::DebugLog
