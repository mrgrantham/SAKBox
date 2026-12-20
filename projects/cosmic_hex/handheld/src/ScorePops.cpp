#include <CosmicHex/Handheld/ScorePops.hpp>

#include <ScratchPadd/Motion/Motion.hpp>

#include <algorithm>

namespace CosmicHex::Handheld {

void ScorePops::risen(std::vector<Rise> &rises, const std::vector<int> &values, double at,
                      bool first) {
  rises.resize(values.size());
  for (std::size_t p = 0; p < values.size(); ++p) {
    Rise &rise = rises[p];
    if (first || values[p] < rise.to) { // (the start, or fewer: nothing pops)
      rise = {values[p], values[p], -1e9};
      continue;
    }
    if (values[p] > rise.to)
      rise = {rise.to, values[p], at};
  }
}

void ScorePops::saw(const std::vector<int> &points, const std::vector<int> &badges, double now) {
  const bool wasPopping = popping(now);
  risen(points_, points, now, !seen_);
  risen(badges_, badges, now, !seen_);
  seen_ = true;
  if (!wasPopping && popping(now))
    popsSince_ = now;
}

std::optional<double> ScorePops::soundKey(double now) const {
  return popping(now) ? std::optional(popsSince_) : std::nullopt;
}

std::vector<SoundMark> ScorePops::soundMarks(int you) const {
  std::vector<SoundMark> marks;
  const auto loudness = [you](std::size_t player) {
    return you < 0 || static_cast<int>(player) == you ? 1.0f : kQuieterBots;
  };
  for (std::size_t p = 0; p < points_.size(); ++p) {
    const Rise &rise = points_[p];
    if (rise.at < popsSince_)
      continue;
    for (int dash = rise.from; dash < rise.to; ++dash)
      addMark(marks, {.at = rise.at + kSoundAt + kStagger * (dash - rise.from),
                      .moment = SoundMoment::Point,
                      .loudness = loudness(p),
                      .pitch = pitchOfSteps(pointSteps(dash + 1))});
  }
  for (std::size_t p = 0; p < badges_.size(); ++p) {
    const Rise &rise = badges_[p];
    if (rise.at < popsSince_)
      continue;
    for (int badge = rise.from; badge < rise.to; ++badge)
      for (std::size_t i = 0; i < kBadgeSteps.size(); ++i)
        addMark(marks, {.at = rise.at + kSoundAt + kStagger * (badge - rise.from) +
                              kBadgeBeat * static_cast<double>(i),
                        .moment = SoundMoment::Badge,
                        .loudness = loudness(p),
                        .pitch = pitchOfSteps(kBadgeSteps[i])});
  }
  return marks;
}

float ScorePops::sizeOf(const std::vector<Rise> &rises, int player, int index, double now) {
  if (player < 0 || static_cast<std::size_t>(player) >= rises.size())
    return 1;
  const Rise &rise = rises[static_cast<std::size_t>(player)];
  if (index < rise.from || index >= rise.to)
    return 1;
  const auto t =
      static_cast<float>(now - rise.at) - kStagger * static_cast<float>(index - rise.from);
  if (t <= 0)
    return 0;
  return ScratchPadd::Motion::along(ScratchPadd::Motion::Curve::Settle,
                                    std::min(1.0f, t / kSeconds));
}

float ScorePops::dash(int player, int dash, double now) const {
  return sizeOf(points_, player, dash, now);
}

float ScorePops::badge(int player, int badge, double now) const {
  return sizeOf(badges_, player, badge, now);
}

bool ScorePops::popping(double now) const {
  const auto busy = [&](const std::vector<Rise> &rises) {
    return std::any_of(rises.begin(), rises.end(), [&](const Rise &r) {
      return r.to > r.from &&
             now - r.at < kSeconds + kStagger * static_cast<double>(r.to - r.from - 1);
    });
  };
  return busy(points_) || busy(badges_);
}

} // namespace CosmicHex::Handheld
