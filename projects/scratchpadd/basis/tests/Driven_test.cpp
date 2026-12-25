// The driven path a platform that owns its loop (the web's
// requestAnimationFrame) runs instead of start(): startWorkers() once, pass()
// each tick, then shutdown(). Built twice, as the Runs test is: with threads,
// and as DrivenUnthreaded_test with SCRATCHPADD_NO_THREADS, where every padd
// runs on the thread that drives the system.
#include <ScratchPadd/ScratchPadd.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace {

// A job a padd re-queues to keep itself going: the web's frame job, the one
// that runs each tick and queues the next.
struct Tick {};

// Each of the order padds' own job type, so a broadcast of one reaches only its
// own padd.
struct FirstTick {};
struct SecondTick {};

// A question for EchoPadd, and its answer
struct Ping {};
struct Pong {};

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

// Answers each Ping with a Pong, on a thread of its own where there are
// threads (kDefaultRuns: Steadily), and on the driving thread where there
// aren't. Records that finishing() ran, and on which thread.
class EchoPadd : public ScratchPadd::Base {
public:
  EchoPadd(ScratchPadd::System *system) : Base(system) {
    receive<Ping>([this](const Ping &) { send(Pong{}); });
  }
  void finishing() override { finishedOn = std::this_thread::get_id(); }
  std::string name() override { return "EchoPadd"; }
  ScratchPadd::ControlValueMap generateControls() override { return {}; }
  std::thread::id finishedOn;
};

// A main-thread padd that asks EchoPadd once and counts the answers
class AskerPadd : public ScratchPadd::Base {
public:
  AskerPadd(ScratchPadd::System *system) : Base(system) {
    receive<Pong>([this](const Pong &) { pongs++; });
  }
  void starting() override { send(Ping{}); }
  std::string name() override { return "AskerPadd"; }
  ScratchPadd::Runs runs() override { return ScratchPadd::Runs::OnMainThread; }
  ScratchPadd::ControlValueMap generateControls() override { return {}; }
  int pongs = 0;
};

// A main-thread padd with a repeat(), counting its runs
class RepeatingPadd : public ScratchPadd::Base {
public:
  RepeatingPadd(ScratchPadd::System *system) : Base(system) {}
  std::string name() override { return "RepeatingPadd"; }
  ScratchPadd::Runs runs() override { return ScratchPadd::Runs::OnMainThread; }
  ScratchPadd::ControlValueMap generateControls() override { return {}; }
  std::optional<std::chrono::duration<double>> repeatInterval() override {
    return std::chrono::milliseconds(5);
  }
  void repeat() override { repeats++; }
  int repeats = 0;
};

// Counts the Pings it handles, finishing its messages or not
template <bool Finishes> class CountingPadd : public ScratchPadd::Base {
public:
  CountingPadd(ScratchPadd::System *system) : Base(system) {
    receive<Ping>([this](const Ping &) { pings++; });
  }
  std::string name() override { return Finishes ? "Finishes" : "Drops"; }
  bool finishesMessages() override { return Finishes; }
  ScratchPadd::ControlValueMap generateControls() override { return {}; }
  int pings = 0;
};

// Sends a Ping as it finishes, and another as it's cleaned up
class PartingPadd : public ScratchPadd::Base {
public:
  PartingPadd(ScratchPadd::System *system) : Base(system) {}
  void finishing() override { send(Ping{}); }
  void cleanup() override { sentInCleanup = sendTo(addressOf("Finishes"), Ping{}); }
  std::string name() override { return "PartingPadd"; }
  ScratchPadd::ControlValueMap generateControls() override { return {}; }
  std::optional<bool> sentInCleanup;
};

} // namespace

// startWorkers() runs starting(), which queues the first tick; each pass()
// runs one tick, so after kTimes passes the padd has ticked kTimes times.
// shutdown() runs finishing() and the system stops running.
TEST(DrivenTest, DrivesTheMainThreadPadds) {
  ScratchPadd::SystemImplementation<FramePadd> system;
  system.instantiate();
  ASSERT_FALSE(system.isRunning());
  system.startWorkers(); // prepares, starts the workers, runs starting() (first tick queued)
  EXPECT_TRUE(system.isRunning());
  for (int i = 0; i < FramePadd::kTimes; i++) {
    system.pass();
  }
  const auto &frame = *std::get<std::unique_ptr<FramePadd>>(system.workers());
  EXPECT_EQ(frame.ticks, FramePadd::kTimes);
  EXPECT_FALSE(frame.finished); // shutdown() hasn't run yet
  system.shutdown();
  EXPECT_FALSE(system.isRunning());
  EXPECT_TRUE(frame.finished);
}

// pass() drains the main-thread padds' queued work in the order the system
// lists them
TEST(DrivenTest, DrainsInListOrder) {
  order.clear();
  ScratchPadd::SystemImplementation<FirstPadd, SecondPadd> system;
  system.instantiate();
  system.startWorkers(); // each starting() queues its own job
  system.pass();
  EXPECT_EQ(order, (std::vector<std::string>{"first", "second"}));
  system.shutdown();
}

// A driven system can have a padd on a thread of its own: its answer reaches
// the main-thread padd on a later pass(), and shutdown() joins its thread
// after its finishing(). Without threads it runs on the driving thread.
TEST(DrivenTest, DrivesAlongsideAPaddOnItsOwnThread) {
  ScratchPadd::SystemImplementation<AskerPadd, EchoPadd> system;
  system.instantiate();
  system.startWorkers(); // AskerPadd's starting() sends the Ping
  const auto &asker = *std::get<std::unique_ptr<AskerPadd>>(system.workers());
  const auto &echo = *std::get<std::unique_ptr<EchoPadd>>(system.workers());
  const auto giveUpAt = std::chrono::steady_clock::now() + std::chrono::seconds(5);
  while (asker.pongs == 0 && std::chrono::steady_clock::now() < giveUpAt) {
    system.pass();
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  EXPECT_EQ(asker.pongs, 1);
  system.shutdown();
  EXPECT_FALSE(system.isRunning());
  EXPECT_FALSE(echo.isRunning());
  if (ScratchPadd::kHasThreads) {
    EXPECT_NE(echo.finishedOn, std::this_thread::get_id());
  } else {
    EXPECT_EQ(echo.finishedOn, std::this_thread::get_id());
  }
}

// shutdown() runs once: a second call is misuse, and fails an assert (in
// builds that keep asserts; release builds don't check)
#if !defined(NDEBUG) && GTEST_HAS_DEATH_TEST
TEST(DrivenDeathTest, ShutdownTwiceAsserts) {
  GTEST_FLAG_SET(death_test_style, "threadsafe");
  EXPECT_DEATH(
      {
        ScratchPadd::SystemImplementation<FramePadd> system;
        system.instantiate();
        system.startWorkers();
        system.shutdown();
        system.shutdown();
      },
      "shutdown\\(\\) once");
}
#endif

// A repeat() runs from pass(): queued by the timer's thread where there are
// threads, and where there aren't (the web's default build), by pass()
// itself when it's due.
TEST(DrivenTest, RepeatsFromPass) {
  ScratchPadd::SystemImplementation<RepeatingPadd> system;
  system.instantiate();
  system.startWorkers();
  const auto &padd = *std::get<std::unique_ptr<RepeatingPadd>>(system.workers());
  const auto giveUpAt = std::chrono::steady_clock::now() + std::chrono::seconds(5);
  while (padd.repeats < 3 && std::chrono::steady_clock::now() < giveUpAt) {
    system.pass();
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  EXPECT_GE(padd.repeats, 3);
  system.shutdown();
}

// What a padd is sent as the system shuts down is dropped, unless it
// finishes its messages: then it's handled once every padd has finished,
// before its cleanup(), and any sent later is refused
TEST(DrivenTest, FinishesTheMessagesOfAPaddThatAsks) {
  ScratchPadd::SystemImplementation<CountingPadd<true>, CountingPadd<false>, PartingPadd> system;
  system.instantiate();
  system.startWorkers();
  system.shutdown();
  EXPECT_EQ(std::get<0>(system.workers())->pings, 1);
  EXPECT_EQ(std::get<1>(system.workers())->pings, 0);
  EXPECT_EQ(std::get<2>(system.workers())->sentInCleanup, false);
  EXPECT_EQ(std::get<0>(system.workers())->pendingWorkCount(), 0);
}
