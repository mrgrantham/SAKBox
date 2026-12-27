// The game's tunes: each in time order, its notes ended, its length past
// its last note; the title's and a game's loop, the fanfare plays once and
// is short; a game's music changes as it goes, and the final round's is
// tenser; and on the DS, where each note rings out on a hardware channel
// of its own, the music leaves the sounds most of the sixteen
#include <CosmicHex/Handheld/GameSoundSamples.hpp>
#include <CosmicHex/Handheld/GameTunes.hpp>

#include <ScratchPadd/Audio/MadeSounds.hpp>
#include <ScratchPadd/Audio/MidiEvent.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <set>
#include <utility>
#include <vector>

using namespace CosmicHex::Handheld;
using ScratchPadd::Audio::MidiEvent;

namespace {
// The game's own tunes, whatever's in the sounds folder
[[maybe_unused]] const bool kMadeTunes = [] {
  GameSoundSamples::use(GameSoundSamples::Packs::kMade);
  return true;
}();

constexpr std::array<Tune, kTunes> kAllTunes{Tune::Title, Tune::Game, Tune::FinalRound,
                                             Tune::Fanfare};
// How long the DS's note rings (MadeSounds::note)
constexpr double kNoteSeconds = 1.5;

// A tune's notes: each one's start (seconds) and key
std::vector<std::pair<double, int>> notesOf(Tune tune) {
  std::vector<std::pair<double, int>> notes;
  for (const auto &timed : sequenceOf(tune)->events)
    if (timed.event.kind() == MidiEvent::NoteOn)
      notes.emplace_back(static_cast<double>(timed.frame) / kTuneTicksPerSecond, timed.event.data1);
  return notes;
}
} // namespace

TEST(GameTunesTest, EachInTimeOrderItsNotesEnded) {
  for (const Tune tune : kAllTunes) {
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
  EXPECT_TRUE(loops(Tune::FinalRound));
  EXPECT_FALSE(loops(Tune::Fanfare));
  EXPECT_LT(secondsOf(Tune::Fanfare), 2.5);
  EXPECT_LT(volumeOf(Tune::Game), volumeOf(Tune::Title)); // (under the game's sounds)
  EXPECT_LE(volumeOf(Tune::FinalRound), volumeOf(Tune::Game));
}

// The most notes ringing at once, looping, as the DS rings each: at most a
// third of its sixteen channels
TEST(GameTunesTest, TheMusicLeavesTheSoundsTheirChannels) {
  for (const Tune tune : {Tune::Title, Tune::Game, Tune::FinalRound}) {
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

// A game's music isn't one phrase over and over (the second polish
// review: about 95 times a game): its 16-beat phrases differ, some moved
// to another key, one a bar sparser, and it rests a while before it starts
// over, over a minute on
TEST(GameTunesTest, AGamesMusicChangesAsItGoes) {
  const double phraseSeconds = 12; // (16 beats)
  EXPECT_GE(secondsOf(Tune::Game), 60);
  const auto notes = notesOf(Tune::Game);
  std::set<std::vector<int>> phrases;
  std::size_t fewest = notes.size(), most = 0;
  for (double from = 0; from + phraseSeconds <= secondsOf(Tune::Game); from += phraseSeconds) {
    std::vector<int> keys;
    for (const auto &[at, key] : notes)
      if (from <= at && at < from + phraseSeconds)
        keys.push_back(key);
    phrases.insert(keys);
    fewest = std::min(fewest, keys.size());
    most = std::max(most, keys.size());
  }
  EXPECT_GE(phrases.size(), 4u);
  EXPECT_LT(fewest, most * 2 / 3); // (a sparser phrase)
  // (two bars with no note at all, at the end)
  EXPECT_LE(notes.back().first, secondsOf(Tune::Game) - 2 * 4 * 0.75);
}

// The final round's music: tenser than a game's, its notes closer
// together and its melody higher
TEST(GameTunesTest, TheFinalRoundsMusicIsTenser) {
  const auto perSecond = [](Tune tune) {
    return static_cast<double>(notesOf(tune).size()) / secondsOf(tune);
  };
  const auto highest = [](Tune tune) {
    int top = 0;
    for (const auto &[at, key] : notesOf(tune))
      top = std::max(top, key);
    return top;
  };
  EXPECT_GT(perSecond(Tune::FinalRound), perSecond(Tune::Game) * 1.3);
  EXPECT_GT(highest(Tune::FinalRound), highest(Tune::Game));
}
