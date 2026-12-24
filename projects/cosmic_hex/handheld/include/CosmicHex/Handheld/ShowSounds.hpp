// ShowSounds.hpp - the shows' sounds on their clocks: a timeline for each
// show that marks its sounds (SoundTimeline), and the HUD's points and
// badges popping in (ScorePops: not a show in the log), and the one vector
// each frame's marks are made into, one timeline after another: kept, so
// once it has grown a frame allocates nothing (the DS's heap breaks up:
// README, Performance on the DS). GameShows says which show each timeline
// follows and makes its marks.
//
//   sounds.follow(sounds.dealt, key, showsNow, marking, gameSounds, now, bot,
//                 [&](std::vector<SoundMark> &marks) { dealt.soundMarks(marks); });
//   sounds.skipped();  // (B: only an ending's sound of what's cut short)
#pragma once

#include <CosmicHex/Handheld/GameSounds.hpp>
#include <CosmicHex/Handheld/ShowLog.hpp>

#include <optional>
#include <vector>

namespace CosmicHex::Handheld {

class ShowSounds {
public:
  SoundTimeline flights{ShowKind::CardFlights}, cardPlay{ShowKind::CardPlay},
      dealt{ShowKind::Dealt}, banner{ShowKind::Banner}, pieces{ShowKind::Pieces},
      discovery{ShowKind::Discovery}, homePay{ShowKind::HomePay};
  SoundTimeline score{std::nullopt};

  // A timeline told its show this frame (`key`: which one, none with no
  // show), on `clock`: its marks made by `addMarks` only while it has one
  // and `marking` (Animations Off: only the results sound), else it only
  // forgets the last
  template <typename AddMarks>
  void follow(SoundTimeline &timeline, std::optional<double> key, double clock, bool marking,
              GameSounds &sounds, double now, bool bot, const AddMarks &addMarks) {
    marks_.clear();
    if (key && marking)
      addMarks(marks_);
    timeline.follow(key, marks_, clock, sounds, now, bot);
  }
  // B took the shows to their ends: only an ending's sound of what was cut
  // short (not the banner's, nor the points')
  void skipped() {
    for (SoundTimeline *timeline : {&flights, &cardPlay, &dealt, &pieces, &discovery, &homePay})
      timeline->skipped();
  }

private:
  std::vector<SoundMark> marks_;
};

} // namespace CosmicHex::Handheld
