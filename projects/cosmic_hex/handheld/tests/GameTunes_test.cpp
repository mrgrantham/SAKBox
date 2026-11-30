// The game's tunes: each in time order, its notes ended, its length past
// its last note; the title's and a game's loop, the fanfare plays once and
// is short; and on the DS, where each note rings out on a hardware channel
// of its own, the music leaves the sounds most of the sixteen
#include <CosmicHex/Handheld/GameTunes.hpp>

#include <ScratchPadd/Audio/MadeSounds.hpp>
#include <ScratchPadd/Audio/MidiEvent.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <vector>

using namespace CosmicHex::Handheld;
using ScratchPadd::Audio::MidiEvent;

namespace {
constexpr std::array<Tune, 3> kTunes{Tune::Title, Tune::Game, Tune::Fanfare};
// How long the DS's note rings (MadeSounds::note)
constexpr double kNoteSeconds = 1.5;
} // namespace

TEST(GameTunesTest, EachInTimeOrderItsNotesEnded) {
  for (const Tune tune : kTunes) {
    const auto sequence = sequenceOf(tune);
    ASSERT_TRUE(sequence) << nameOf(tune);
    const auto &events = sequence->events;
    EXPECT_TRUE(std::is_sorted(events.begin(), events.end(), [](const auto &a, const auto &b) {
      return a.frame < b.frame;
    })) << nameOf(tune);
    int ons = 0, offs = 0;
    for (const auto &timed : events) {
      ons += timed.event.kind() == MidiEvent::NoteOn ? 1 : 0;
      offs += timed.event.kind() == MidiEvent::NoteOff ? 1 : 0;
      EXPECT_LE(timed.frame, sequence->frames) << nameOf(tune);
    }
    EXPECT_GT(ons, 0) << nameOf(tune);
    EXPECT_EQ(ons, offs) << nameOf(tune);
    EXPECT_NEAR(secondsOf(tune), static_cast<double>(sequence->frames) / kTuneTicksPerSecond,
                0.002);
    EXPECT_GT(volumeOf(tune), 0);
  }
  EXPECT_TRUE(loops(Tune::Title));
  EXPECT_TRUE(loops(Tune::Game));
  EXPECT_FALSE(loops(Tune::Fanfare));
  EXPECT_LT(secondsOf(Tune::Fanfare), 2.5);
  EXPECT_LT(volumeOf(Tune::Game), volumeOf(Tune::Title)); // (under the game's sounds)
}

// The most notes ringing at once, looping, as the DS rings each: at most a
// third of its sixteen channels
TEST(GameTunesTest, TheMusicLeavesTheSoundsTheirChannels) {
  for (const Tune tune : {Tune::Title, Tune::Game}) {
    const auto sequence = sequenceOf(tune);
    std::vector<double> starts;
    for (const auto &timed : sequence->events)
      if (timed.event.kind() == MidiEvent::NoteOn)
        starts.push_back(static_cast<double>(timed.frame) / kTuneTicksPerSecond);
    std::size_t most = 0;
    for (const double at : starts) {
      std::size_t ringing = 0;
      for (const double start : starts)
        for (const double loop : {0.0, secondsOf(tune)}) // (and from the loop before)
          ringing += start - loop <= at && at < start - loop + kNoteSeconds ? 1 : 0;
      most = std::max(most, ringing);
    }
    EXPECT_LE(most, 16u / 3) << nameOf(tune);
  }
}
