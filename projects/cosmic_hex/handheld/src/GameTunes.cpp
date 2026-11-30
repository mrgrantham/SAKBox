#include <CosmicHex/Handheld/GameTunes.hpp>

#include <ScratchPadd/Audio/MidiEvent.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <vector>

namespace CosmicHex::Handheld {

namespace {

using ScratchPadd::Audio::MidiEvent;
using ScratchPadd::Audio::MidiSequence;

// A note of a tune: when (in beats), which key (MIDI's), how long it's held
// (beats) and how hard
struct Note {
  double beat;
  int key;
  double beats;
  int velocity;
};

constexpr int kChannel = 0;
constexpr int kVibraphone = 11; // (General MIDI's 12th: the DS's note is like one)

// The title: A minor, F, C, G, an arpeggio a beat over a bass note a bar
constexpr double kTitleBeatSeconds = 0.5;
constexpr double kTitleBeats = 16;
constexpr std::array<Note, 20> kTitle{{
    {0, 45, 4, 70},  {0, 69, 1, 60},  {1, 72, 1, 55},  {2, 76, 1, 60},  {3, 72, 1, 50},
    {4, 41, 4, 70},  {4, 65, 1, 60},  {5, 69, 1, 55},  {6, 72, 1, 60},  {7, 69, 1, 50},
    {8, 48, 4, 70},  {8, 64, 1, 60},  {9, 67, 1, 55},  {10, 72, 1, 60}, {11, 67, 1, 50},
    {12, 43, 4, 70}, {12, 62, 1, 60}, {13, 67, 1, 55}, {14, 71, 1, 60}, {15, 74, 1, 55},
}};

// A game: slower and sparser, D minor, B flat, F, C
constexpr double kGameBeatSeconds = 0.75;
constexpr double kGameBeats = 16;
constexpr std::array<Note, 13> kGame{{
    {0, 50, 4, 60},
    {1, 69, 1, 45},
    {2.5, 65, 1, 40},
    {4, 46, 4, 60},
    {5, 65, 1, 45},
    {6.5, 74, 1, 40},
    {8, 53, 4, 60},
    {9, 72, 1, 45},
    {10.5, 69, 1, 40},
    {12, 48, 4, 60},
    {13, 67, 1, 45},
    {14, 76, 1, 45},
    {15, 74, 1, 40},
}};

// The win: up a C major arpeggio, and its chord held
constexpr double kFanfareBeatSeconds = 0.14;
constexpr double kFanfareBeats = 11;
constexpr std::array<Note, 8> kFanfare{{
    {0, 67, 1, 90},
    {1, 72, 1, 95},
    {2, 76, 1, 100},
    {3, 79, 1, 105},
    {4.5, 72, 6, 80},
    {4.5, 76, 6, 80},
    {4.5, 79, 6, 80},
    {4.5, 84, 6, 95},
}};

struct Score {
  std::span<const Note> notes;
  double beatSeconds, beats;
};

Score scoreOf(Tune tune) {
  switch (tune) {
  case Tune::Title:
    return {kTitle, kTitleBeatSeconds, kTitleBeats};
  case Tune::Game:
    return {kGame, kGameBeatSeconds, kGameBeats};
  case Tune::Fanfare:
    break;
  }
  return {kFanfare, kFanfareBeatSeconds, kFanfareBeats};
}

std::uint32_t ticks(double beats, double beatSeconds) {
  return static_cast<std::uint32_t>(std::lround(beats * beatSeconds * kTuneTicksPerSecond));
}

std::shared_ptr<const MidiSequence> made(const Score &score) {
  auto sequence = std::make_shared<MidiSequence>();
  sequence->events.push_back(
      {.frame = 0, .event = MidiEvent::programChange(kChannel, kVibraphone)});
  for (const Note &note : score.notes) {
    sequence->events.push_back({.frame = ticks(note.beat, score.beatSeconds),
                                .event = MidiEvent::noteOn(kChannel, note.key, note.velocity)});
    sequence->events.push_back({.frame = ticks(note.beat + note.beats, score.beatSeconds),
                                .event = MidiEvent::noteOff(kChannel, note.key)});
  }
  // (in time order, a note's end before another's start at the same time)
  std::stable_sort(
      sequence->events.begin(), sequence->events.end(),
      [](const MidiSequence::Timed &a, const MidiSequence::Timed &b) { return a.frame < b.frame; });
  sequence->frames = ticks(score.beats, score.beatSeconds);
  return sequence;
}

} // namespace

std::string_view nameOf(Tune tune) {
  constexpr std::array<std::string_view, 3> kNames{"title", "game", "fanfare"};
  return kNames[static_cast<std::size_t>(tune)];
}

std::shared_ptr<const MidiSequence> sequenceOf(Tune tune) {
  static const std::array<std::shared_ptr<const MidiSequence>, 3> kSequences{
      made(scoreOf(Tune::Title)), made(scoreOf(Tune::Game)), made(scoreOf(Tune::Fanfare))};
  return kSequences[static_cast<std::size_t>(tune)];
}

bool loops(Tune tune) { return tune != Tune::Fanfare; }

double secondsOf(Tune tune) {
  const Score score = scoreOf(tune);
  return score.beats * score.beatSeconds;
}

float volumeOf(Tune tune) {
  switch (tune) {
  case Tune::Title:
    return 0.5f;
  case Tune::Game:
    return 0.35f; // (under the game's sounds)
  case Tune::Fanfare:
    break;
  }
  return 0.6f;
}

} // namespace CosmicHex::Handheld
