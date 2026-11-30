// LinkSimulator.hpp - a slower, less steady link than localhost's, for
// tests: each message held for a delay, give or take some jitter, and now
// and then the link stalls (nothing gets through either way) for a while,
// as Wi-Fi does (VGO ch. 11: 100 ms to start with, up to 500, and
// silences). Messages still arrive in the order they were sent, as over
// TCP. A SeatTablePadd puts its messages through one both ways; with no
// conditions (the default) they pass straight through.
//
//   LinkSimulator link({.delay = 100ms, .jitter = 50ms, .stallEvery = 5s, .stallFor = 1s});
//   const Clock::time_point arrives = link.arrives(Clock::now(), LinkSimulator::Way::Down);
#pragma once

#include <SeededRandom/Generator.hpp>
#include <SeededRandom/Seed.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>

namespace CosmicHex::NetPlay {

struct LinkConditions {
  std::chrono::milliseconds delay{0}, jitter{0};
  // A stall about every `stallEvery` (half to one and a half times it), for
  // `stallFor`; none when it's zero
  std::chrono::milliseconds stallEvery{0}, stallFor{0};
  std::uint64_t seed = 1;
};

class LinkSimulator {
public:
  using Clock = std::chrono::steady_clock;
  enum class Way : std::uint8_t { Up, Down }; // (to the host, from it)

  explicit LinkSimulator(LinkConditions conditions = {})
      : conditions_(conditions),
        random_(SeededRandom::Seed::mixedFrom(conditions.seed).stream("link")) {}

  // Whether messages pass straight through (no delay, no stalls)
  bool straight() const {
    return conditions_.delay.count() == 0 && conditions_.jitter.count() == 0 &&
           conditions_.stallEvery.count() == 0;
  }
  // When a message sent now arrives: after any stall the link is in, the
  // delay and some of the jitter, and never before one sent earlier
  Clock::time_point arrives(Clock::time_point now, Way way) {
    Clock::time_point at = std::max(now, stalledUntil(now));
    at += conditions_.delay + randomPart(conditions_.jitter);
    Clock::time_point &last = way == Way::Up ? lastUp_ : lastDown_;
    last = std::max(last, at);
    return last;
  }

private:
  std::chrono::milliseconds randomPart(std::chrono::milliseconds most) {
    const auto count = static_cast<std::uint32_t>(most.count());
    return std::chrono::milliseconds(count == 0 ? 0 : random_.below(count + 1));
  }
  // The end of the stall the link is in at `now` (or of the last one)
  Clock::time_point stalledUntil(Clock::time_point now) {
    if (conditions_.stallEvery.count() == 0)
      return now;
    const auto every = [&] {
      return conditions_.stallEvery / 2 + randomPart(conditions_.stallEvery);
    };
    if (!nextStall_)
      nextStall_ = now + every();
    while (now >= *nextStall_) {
      stallEnd_ = *nextStall_ + conditions_.stallFor;
      nextStall_ = stallEnd_ + every();
    }
    return stallEnd_;
  }

  LinkConditions conditions_;
  SeededRandom::Generator random_;
  std::optional<Clock::time_point> nextStall_;
  Clock::time_point stallEnd_{}, lastUp_{}, lastDown_{};
};

} // namespace CosmicHex::NetPlay
