// The driven path a platform that owns its own loop (the web's
// requestAnimationFrame) runs instead of start(): startWorkers() prepares and
// starts the workers and runs each main-thread padd's starting() once, pass()
// drains the main-thread padds' queued work once -- a job that re-queues itself
// runs on the NEXT pass(), not the one that ran it -- and stop() then
// shutdown() tear the system down. It is the same code start() runs (startWorkers()
// then the blocking loop then shutdown()), so a system driven this way is the
// web's, and the same test runs natively. Built as usual, with threads, and
// DrivenUnthreaded_test with SCRATCHPADD_NO_THREADS, as the Runs test is: a
// platform without threads runs every padd on the thread that drove it, which
// is the web's.
#include <ScratchPadd/ScratchPadd.hpp>

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace {

// A job a padd re-queues to keep itself going: the web's frame job, the one
// that runs each tick and queues the next.
struct Tick {};

// Each of the order padds' own job type, so a broadcast of one reaches only its
// own padd.
struct FirstTick {};
struct SecondTick {};

// The order the padds' jobs ran in, for DrainsInListOrder. The padds are
// main-thread, so they run on the thread that drives the system, and a plain
// vector is safe (as the Runs test's paddsReported is).
std::vector<std::string> order;

// Drives itself: starting() (run once, by startWorkers()) queues the first tick,
// and each tick queues the next with sendIncludeSender -- send() would skip the
// sender, so a padd can't re-queue itself with it. A job that re-queues itself
// runs on the NEXT pass(): takeAll swaps the live queue out before the work
// runs, so the tick a pass() runs queues its successor for the next one. It
// records that finishing() ran, so a test can tell shutdown() did.
class FramePadd : public ScratchPadd::Base {
public:
  FramePadd(ScratchPadd::System *system) : Base(system) {
    receive<Tick>([this](const Tick &) {
      ticks++;
      if (ticks < kTimes)
        sendIncludeSender(Tick{}); // runs on the next pass()
    });
  }
  void starting() override { sendIncludeSender(Tick{}); }
  void finishing() override { finished = true; }
  std::string name() override { return "FramePadd"; }
  ScratchPadd::Runs runs() override { return ScratchPadd::Runs::OnMainThread; }
  ScratchPadd::ControlValueMap generateControls() override { return {}; }
  int ticks = 0;
  bool finished = false;
  static constexpr int kTimes = 5;
};

// Each starting() (run once by startWorkers()) queues a job of its own type --
// its own, so a padd only runs its own job -- that appends its name. pass() runs
// the jobs in the order the system lists the padds.
class FirstPadd : public ScratchPadd::Base {
public:
  FirstPadd(ScratchPadd::System *system) : Base(system) {
    receive<FirstTick>([](const FirstTick &) { order.push_back("first"); });
  }
  void starting() override { sendIncludeSender(FirstTick{}); }
  std::string name() override { return "FirstPadd"; }
  ScratchPadd::Runs runs() override { return ScratchPadd::Runs::OnMainThread; }
  ScratchPadd::ControlValueMap generateControls() override { return {}; }
};

class SecondPadd : public ScratchPadd::Base {
public:
  SecondPadd(ScratchPadd::System *system) : Base(system) {
    receive<SecondTick>([](const SecondTick &) { order.push_back("second"); });
  }
  void starting() override { sendIncludeSender(SecondTick{}); }
  std::string name() override { return "SecondPadd"; }
  ScratchPadd::Runs runs() override { return ScratchPadd::Runs::OnMainThread; }
  ScratchPadd::ControlValueMap generateControls() override { return {}; }
};

} // namespace

// startWorkers() runs starting() and queues the first tick, each pass() runs one
// tick, and a job that re-queues itself runs on the next pass(), so after
// kTimes passes the padd has ticked kTimes times. stop() then shutdown() tear it
// down: finishing() runs and the system stops running.
TEST(DrivenTest, DrivesTheMainThreadPadds) {
  ScratchPadd::SystemImplementation<FramePadd> system;
  system.instantiate();
  ASSERT_FALSE(system.isRunning());
  system.startWorkers(); // prepares, starts the workers, runs starting() (first tick queued)
  EXPECT_TRUE(system.isRunning());
  for (int i = 0; i < FramePadd::kTimes; i++) {
    system.pass();
  }
  const auto &frame = *std::get<std::unique_ptr<FramePadd>>(system.getWorkers());
  EXPECT_EQ(frame.ticks, FramePadd::kTimes);
  EXPECT_FALSE(frame.finished); // shutdown() hasn't run yet
  system.stop();
  system.shutdown();
  EXPECT_FALSE(system.isRunning());
  EXPECT_TRUE(frame.finished);
}

// pass() drains the main-thread padds' queued work in the order the system lists
// them: FirstPadd's job runs before SecondPadd's -- the order the web relies on
// (the UI, then the loop, then the audio, each a padd, drained in that order).
TEST(DrivenTest, DrainsInListOrder) {
  order.clear();
  ScratchPadd::SystemImplementation<FirstPadd, SecondPadd> system;
  system.instantiate();
  system.startWorkers(); // each starting() queues its own job
  system.pass();
  EXPECT_EQ(order, (std::vector<std::string>{"first", "second"}));
  system.stop();
  system.shutdown();
}
