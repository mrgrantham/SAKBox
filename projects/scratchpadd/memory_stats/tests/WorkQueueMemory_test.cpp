// What the padds' work queues allocate, with the counting allocator linked:
// nothing on a pass with no work, as most of a console app's padds have in
// most frames; one small block for a job, and none of it kept after. Built
// twice, as basis's Driven_test is: with threads and without.
#include <ScratchPadd/MemoryStats.hpp>
#include <ScratchPadd/ScratchPadd.hpp>
#include <ScratchPadd/WorkQueue.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <thread>

namespace {

namespace MS = ScratchPadd::MemoryStats;
// The most a job takes: its own size, which is the library's (std::function is
// twice as big with Microsoft's), and what an allocator rounds that up by
// (glibc's gives 56 bytes for 48). Two jobs' room would be more.
constexpr std::size_t kJobBytes = sizeof(ScratchPadd::WorkQueue::Job) + 16;

class MainThreadPadd : public ScratchPadd::Base {
public:
  using Base::Base;
  ScratchPadd::Runs runs() override { return ScratchPadd::Runs::OnMainThread; }
  ScratchPadd::ControlValueMap generateControls() override { return {}; }
};

// Has nothing to do
class IdlePadd : public MainThreadPadd {
public:
  using MainThreadPadd::MainThreadPadd;
  std::string name() override { return "Idle"; }
};

// Queues its next frame in each, as a console's screen does, and once
// `burst` jobs more
class FramesPadd : public MainThreadPadd {
public:
  using MainThreadPadd::MainThreadPadd;
  std::string name() override { return "Frames"; }
  void starting() override {
    push([this] { frame(); });
  }
  int frames = 0, burst = 0;

private:
  void frame() {
    ++frames;
    for (; burst > 0; --burst)
      push([] {});
    push([this] { frame(); });
  }
};

// Repeats, doing nothing
class RepeatingPadd : public MainThreadPadd {
public:
  using MainThreadPadd::MainThreadPadd;
  std::string name() override { return "Repeating"; }
  std::optional<std::chrono::duration<double>> repeatInterval() override {
    return std::chrono::milliseconds(1);
  }
  void repeat() override { ++repeats; }
  int repeats = 0;
};

// A system of one padd, driven here
template <typename Padd> struct Driven {
  ScratchPadd::SystemImplementation<Padd> system;
  Driven() {
    system.instantiate();
    system.startWorkers();
  }
  ~Driven() { system.shutdown(); }
  Padd &padd() { return *std::get<std::unique_ptr<Padd>>(system.workers()); }
  void passes(int n) {
    for (int i = 0; i < n; ++i)
      system.pass();
  }
};

} // namespace

TEST(WorkQueueMemoryTest, APassWithNoWorkAllocatesNothing) {
  ASSERT_TRUE(MS::linked());
  Driven<IdlePadd> app;
  app.passes(3);
  MS::Reader reader;
  app.passes(100);
  EXPECT_EQ(reader.take().all.allocations, 0u);
}

TEST(WorkQueueMemoryTest, AJobAPassAllocatesOnce) {
  Driven<FramesPadd> app;
  app.passes(3);
  MS::Reader reader;
  app.passes(100);
  const MS::Counts counts = reader.take().all;
  EXPECT_LE(counts.allocations, 100u);
  EXPECT_LE(counts.bytesAllocated, 100u * kJobBytes); // (no more)
  EXPECT_EQ(app.padd().frames, 103);
}

TEST(WorkQueueMemoryTest, ARepeatAllocatesOnce) {
  Driven<RepeatingPadd> app;
  const auto repeatsTo = [&](int repeats) {
    const auto giveUpAt = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (app.padd().repeats < repeats && std::chrono::steady_clock::now() < giveUpAt) {
      app.system.pass();
      std::this_thread::sleep_for(std::chrono::microseconds(100));
    }
    EXPECT_GE(app.padd().repeats, repeats);
  };
  repeatsTo(5);
  MS::Reader reader;
  const int before = app.padd().repeats;
  repeatsTo(25);
  // (and one more, should its timer have queued the next already)
  EXPECT_LE(reader.take().all.allocations, static_cast<unsigned>(app.padd().repeats - before) + 1);
}

// The room a burst of work took is given back
TEST(WorkQueueMemoryTest, ABurstsRoomIsGivenBack) {
  Driven<FramesPadd> app;
  app.passes(3);
  MS::Reader reader;
  // (counted from here: what the tests before it left in use is there too)
  const std::int64_t before = reader.take().all.inUse;
  app.padd().burst = 1000;
  app.passes(1);
  EXPECT_GT(reader.take().all.inUse - before, 1000 * 16);
  app.passes(3);
  // (the next frame's job at most)
  EXPECT_LE(reader.take().all.inUse - before, static_cast<std::int64_t>(kJobBytes));
}
