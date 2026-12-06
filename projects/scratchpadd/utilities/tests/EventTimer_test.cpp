#include <ScratchPadd/EventTimer.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <functional>
#include <thread>
#include <vector>

using namespace std::chrono_literals;

namespace {

// Waits up to `timeout` for `condition` to become true.
template <typename Condition>
bool eventually(Condition condition, std::chrono::milliseconds timeout = 2000ms) {
  const auto deadline = std::chrono::steady_clock::now() + timeout;
  while (!condition()) {
    if (std::chrono::steady_clock::now() > deadline)
      return false;
    std::this_thread::sleep_for(1ms);
  }
  return true;
}

// Runs `check` up to three times, until a run passes, and returns that
// run's result or the last. For the checks of a rate or a tick's time: a
// stall of the test machine (other tests, a busy build) only ever makes
// them late, so a run that meets the bound shows the timer can; a timer
// that's wrong, as the drift below was, misses it every time. The bounds
// stay as tight as one run's.
testing::AssertionResult inOneOfThreeTries(const std::function<testing::AssertionResult()> &check) {
  testing::AssertionResult result = check();
  for (int tries = 1; !result && tries < 3; ++tries)
    result = check();
  return result;
}

} // namespace

// The tries: a check passing on its second try passes; one failing all
// three times fails, with the last try's message
TEST(EventTimerTest, ATimingCheckHasThreeTries) {
  int runs = 0;
  EXPECT_TRUE(inOneOfThreeTries(
      [&] { return ++runs == 2 ? testing::AssertionSuccess() : testing::AssertionFailure(); }));
  EXPECT_EQ(runs, 2);
  runs = 0;
  const testing::AssertionResult never =
      inOneOfThreeTries([&] { return testing::AssertionFailure() << "try " << ++runs; });
  EXPECT_FALSE(never);
  EXPECT_EQ(runs, 3);
  EXPECT_STREQ(never.message(), "try 3");
}

TEST(EventTimerTest, RepeatingEventFiresRepeatedly) {
  ScratchPadd::EventTimer timer;
  std::atomic<int> count{0};
  timer.startRepeatingEvent([&] { ++count; }, 5ms);

  EXPECT_TRUE(timer.isActive());
  EXPECT_TRUE(eventually([&] { return count >= 3; }));
}

// The n-th tick comes at start + n intervals, so the rate is the one asked
// for: a late wake-up or a slow event doesn't push the ticks after it later.
// (Before, each interval was counted from the tick before: on macOS a 2 ms
// repeat ran every 3 ms.)
TEST(EventTimerTest, RepeatsAtTheRateAskedFor) {
  EXPECT_TRUE(inOneOfThreeTries([]() -> testing::AssertionResult {
    ScratchPadd::EventTimer timer;
    std::atomic<int> count{0};
    const auto start = std::chrono::steady_clock::now();
    timer.startRepeatingEvent([&] { ++count; }, 2ms);
    std::this_thread::sleep_for(500ms);
    timer.stop();
    const double seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    // 250 ticks expected; a loaded test machine may skip a few
    const int ticks = count;
    if (ticks >= static_cast<int>(seconds * 500 * 0.9) &&
        ticks <= static_cast<int>(seconds * 500) + 1)
      return testing::AssertionSuccess();
    return testing::AssertionFailure() << ticks << " ticks in " << seconds << " s";
  }));
}

// A slow event: the ticks it ran over are skipped, not run in a burst
TEST(EventTimerTest, SkipsTicksAnEventRanOver) {
  EXPECT_TRUE(inOneOfThreeTries([]() -> testing::AssertionResult {
    ScratchPadd::EventTimer timer;
    std::atomic<int> count{0};
    std::vector<std::chrono::steady_clock::time_point> times(2);
    timer.startRepeatingEvent(
        [&] {
          const int n = count++;
          if (n < 2)
            times[static_cast<std::size_t>(n)] = std::chrono::steady_clock::now();
          if (n == 0)
            std::this_thread::sleep_for(35ms); // over three 10 ms ticks
        },
        10ms);
    if (!eventually([&] { return count >= 2; }))
      return testing::AssertionFailure() << "no second tick";
    timer.stop();
    // The next tick on the timeline after it finished: no sooner than 35 ms
    const auto gap = times[1] - times[0];
    if (gap >= 35ms && gap < 60ms)
      return testing::AssertionSuccess();
    return testing::AssertionFailure()
           << std::chrono::duration<double, std::milli>(gap).count() << " ms to the next tick";
  }));
}

TEST(EventTimerTest, StopEndsRepeatingEvents) {
  ScratchPadd::EventTimer timer;
  std::atomic<int> count{0};
  timer.startRepeatingEvent([&] { ++count; }, 5ms);
  ASSERT_TRUE(eventually([&] { return count >= 1; }));

  timer.stop();
  EXPECT_FALSE(timer.isActive());

  // stop() joins the timer thread, so no event can run after it returns.
  const int countAfterStop = count;
  std::this_thread::sleep_for(50ms);
  EXPECT_EQ(count, countAfterStop);
}

TEST(EventTimerTest, StopDoesNotWaitForInterval) {
  ScratchPadd::EventTimer timer;
  timer.startRepeatingEvent([] {}, 10s);

  const auto start = std::chrono::steady_clock::now();
  timer.stop();
  EXPECT_LT(std::chrono::steady_clock::now() - start, 1s);
}

TEST(EventTimerTest, DestructorStopsTimer) {
  std::atomic<int> count{0};
  {
    ScratchPadd::EventTimer timer;
    timer.startRepeatingEvent([&] { ++count; }, 1ms);
    ASSERT_TRUE(eventually([&] { return count >= 1; }));
  }
  const int countAfterDestroy = count;
  std::this_thread::sleep_for(20ms);
  EXPECT_EQ(count, countAfterDestroy);
}

TEST(EventTimerTest, TimedEventFiresOnce) {
  ScratchPadd::EventTimer timer;
  std::atomic<int> count{0};
  timer.startTimedEvent([&] { ++count; }, 10);

  EXPECT_TRUE(eventually([&] { return count == 1; }));
  EXPECT_TRUE(eventually([&] { return !timer.isActive(); }));
  EXPECT_EQ(count, 1);
}

TEST(EventTimerTest, StopCancelsPendingTimedEvent) {
  ScratchPadd::EventTimer timer;
  std::atomic<int> count{0};
  timer.startTimedEvent([&] { ++count; }, 50);

  timer.stop();
  std::this_thread::sleep_for(100ms);
  EXPECT_EQ(count, 0);
}

TEST(EventTimerTest, StopFromInsideEventDoesNotDeadlock) {
  ScratchPadd::EventTimer timer;
  std::atomic<int> count{0};
  timer.startRepeatingEvent(
      [&] {
        ++count;
        timer.stop();
      },
      1ms);

  EXPECT_TRUE(eventually([&] { return !timer.isActive(); }));
  EXPECT_EQ(count, 1);
}
