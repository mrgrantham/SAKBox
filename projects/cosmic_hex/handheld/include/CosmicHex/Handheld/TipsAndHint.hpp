// TipsAndHint.hpp - the first-time tips as a game goes (Tips: on or off,
// and which have been shown), the one showing and those waiting their turn,
// each shown once; and the idle hint's wait, from when your turn after the
// roll went idle. GameShows says when a tip's moment comes and whether
// you're idle, and tells the touch panel what to show.
//
//   if (tips.take(tip)) ...;           // a tip's moment: true the first time
//   if (tips.showNext()) ...;          // the next waiting, if none shows: true if it does
//   if (tips.close()) ...;             // the one showing closed (A or a touch)
//   hint = tips.idleHint(idle, now);   // each frame: whether the hint is due
#pragma once

#include <CosmicHex/Handheld/Tips.hpp>
#include <ScratchPadd/GameClock.hpp>

#include <chrono>
#include <optional>
#include <vector>

namespace CosmicHex::Handheld {

class TipsAndHint {
public:
  using RealClock = ScratchPadd::GameClock::RealClock;

  // How long your turn after the roll is idle before the hint (seconds)
  static constexpr double kIdleHintSeconds = 8;

  void setTips(Tips tips) { tips_ = tips; }
  const Tips &tips() const { return tips_; }
  const std::optional<Tip> &tip() const { return tip_; }

  // A tip's moment: waiting its turn if it's never been shown (the card
  // told: tips())
  bool take(Tip tip) {
    if (!tips_.take(tip))
      return false;
    waiting_.push_back(tip);
    return true;
  }
  // The next waiting shown, if none is showing
  bool showNext() {
    if (tip_ || waiting_.empty())
      return false;
    tip_ = waiting_.front();
    waiting_.erase(waiting_.begin());
    return true;
  }
  bool close() {
    if (!tip_)
      return false;
    tip_.reset();
    return true;
  }
  // (a game stopped: none showing or waiting)
  void clear() {
    tip_.reset();
    waiting_.clear();
  }

  // Each frame: whether the hint is due, idle since the wait began (a
  // new state, a show or a tip ends it: idle false)
  bool idleHint(bool idle, RealClock::time_point now) {
    if (!idle)
      idleSince_.reset();
    else if (!idleSince_)
      idleSince_ = now;
    return idleSince_ &&
           std::chrono::duration<double>(now - *idleSince_).count() >= kIdleHintSeconds;
  }
  // A new state: the hint's wait starts again
  void restartWait() { idleSince_.reset(); }
  // A touch: not idle, the hint's wait starts again from now
  void touched(RealClock::time_point now) {
    if (idleSince_)
      idleSince_ = now;
  }

private:
  Tips tips_;
  std::optional<Tip> tip_;
  std::vector<Tip> waiting_;
  std::optional<RealClock::time_point> idleSince_;
};

} // namespace CosmicHex::Handheld
