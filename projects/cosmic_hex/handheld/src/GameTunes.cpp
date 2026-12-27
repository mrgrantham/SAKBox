#include <CosmicHex/Handheld/GameTunes.hpp>

#include <CosmicHex/Handheld/GameSoundSamples.hpp>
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
// (beats) and how hard. Kept in four bytes, its times in half beats: the
// DS's program has little room, and every note falls on a half beat.
struct Note {
  constexpr Note(double beat, int key, double beats, int velocity)
      : halfBeat(static_cast<std::uint8_t>(beat * 2)), key(static_cast<std::uint8_t>(key)),
        halfBeats(static_cast<std::uint8_t>(beats * 2)),
        velocity(static_cast<std::uint8_t>(velocity)) {}
  std::uint8_t halfBeat, key, halfBeats, velocity;
};
static_assert(sizeof(Note) == 4);

// A part of a tune's form: a phrase (none: a rest), its keys moved by
// `shift` semitones, the melody's (its keys from kMelodyFrom up, over the
// bass) by `melodyShift` besides, and how many beats it takes
struct Part {
  std::span<const Note> phrase;
  std::int8_t shift = 0, melodyShift = 0;
  std::uint8_t beats = 16;
};
constexpr int kMelodyFrom = 60; // (middle C)

constexpr int kChannel = 0;
constexpr int kVibraphone = 11; // (General MIDI's 12th: the DS's note is like one)

// The title: A minor, F, C, G, an arpeggio a beat over a bass note a bar
constexpr double kTitleBeatSeconds = 0.5;
constexpr std::array<Note, 20> kTitlePhrase{{
    {0, 45, 4, 70},  {0, 69, 1, 60},  {1, 72, 1, 55},  {2, 76, 1, 60},  {3, 72, 1, 50},
    {4, 41, 4, 70},  {4, 65, 1, 60},  {5, 69, 1, 55},  {6, 72, 1, 60},  {7, 69, 1, 50},
    {8, 48, 4, 70},  {8, 64, 1, 60},  {9, 67, 1, 55},  {10, 72, 1, 60}, {11, 67, 1, 50},
    {12, 43, 4, 70}, {12, 62, 1, 60}, {13, 67, 1, 55}, {14, 71, 1, 60}, {15, 74, 1, 55},
}};
constexpr std::array<Part, 1> kTitle{{{kTitlePhrase}}};

// A game: slower and sparser, D minor, B flat, F, C, in phrases that
// follow each other so the loop doesn't wear over a game (the second
// polish review: one phrase heard about 95 times). The theme:
constexpr double kGameBeatSeconds = 0.75;
constexpr std::array<Note, 13> kTheme{{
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
// ...its answer: the bass under the chords' other notes, the melody falling
constexpr std::array<Note, 13> kAnswer{{
    {0, 53, 4, 55},
    {1.5, 74, 1, 42},
    {3, 77, 1, 40},
    {4, 50, 4, 55},
    {5, 74, 1, 45},
    {6.5, 70, 1, 40},
    {8, 45, 4, 55},
    {9, 69, 1, 45},
    {10.5, 72, 1, 40},
    {12, 52, 4, 55},
    {13, 67, 1, 42},
    {14, 64, 1, 40},
    {15, 67, 1, 40},
}};
// ...and a sparse phrase, its third bar a rest
constexpr std::array<Note, 6> kSparse{{
    {0, 50, 4, 55},
    {2, 69, 2, 38},
    {4, 46, 4, 55},
    {6, 65, 2, 36},
    {12, 48, 4, 55},
    {14, 67, 2, 38},
}};
// The form: the theme and its answer, the sparse phrase, the two again a
// fourth up (G minor), and two bars' rest: 90 seconds before it starts over
constexpr std::array<Part, 8> kGame{{
    {kTheme},
    {kAnswer},
    {kTheme},
    {kSparse},
    {kTheme, 5},
    {kAnswer, 5},
    {kSparse},
    {{}, 0, 0, 8},
}};

// The final round: a notch faster, a bass note each half bar and the
// melody a beat, D minor, B flat, G minor and A (its leading note
// unresolved), then the theme and its answer an octave up
constexpr double kFinalRoundBeatSeconds = 0.6;
constexpr std::array<Note, 20> kTension{{
    {0, 50, 2, 58},  {0, 74, 1, 45},  {1, 77, 1, 42},  {2, 50, 2, 50},  {2, 81, 1, 45},
    {4, 46, 2, 58},  {4, 74, 1, 45},  {5, 77, 1, 42},  {6, 46, 2, 50},  {6, 82, 1, 45},
    {8, 43, 2, 58},  {8, 74, 1, 45},  {9, 79, 1, 42},  {10, 43, 2, 50}, {10, 82, 1, 45},
    {12, 45, 2, 58}, {12, 73, 1, 45}, {13, 76, 1, 45}, {14, 45, 2, 52}, {14, 79, 2, 48},
}};
constexpr std::array<Part, 4> kFinalRound{{
    {kTension},
    {kTheme, 0, 12},
    {kTension},
    {kAnswer, 0, 12},
}};

// The win: up a C major arpeggio, and its chord held
constexpr double kFanfareBeatSeconds = 0.14;
constexpr std::array<Note, 8> kFanfarePhrase{{
    {0, 67, 1, 90},
    {1, 72, 1, 95},
    {2, 76, 1, 100},
    {3, 79, 1, 105},
    {4.5, 72, 6, 80},
    {4.5, 76, 6, 80},
    {4.5, 79, 6, 80},
    {4.5, 84, 6, 95},
}};
constexpr std::array<Part, 1> kFanfare{{{kFanfarePhrase, 0, 0, 11}}};

struct Score {
  std::span<const Part> parts;
  double beatSeconds;
};

Score scoreOf(Tune tune) {
  switch (tune) {
  case Tune::Title:
    return {kTitle, kTitleBeatSeconds};
  case Tune::Game:
    return {kGame, kGameBeatSeconds};
  case Tune::FinalRound:
    return {kFinalRound, kFinalRoundBeatSeconds};
  case Tune::Fanfare:
    break;
  }
  return {kFanfare, kFanfareBeatSeconds};
}

int beatsOf(const Score &score) {
  int beats = 0;
  for (const Part &part : score.parts)
    beats += part.beats;
  return beats;
}

std::uint32_t ticks(double beats, double beatSeconds) {
  return static_cast<std::uint32_t>(std::lround(beats * beatSeconds * kTuneTicksPerSecond));
}

std::shared_ptr<const MidiSequence> made(const Score &score) {
  auto sequence = std::make_shared<MidiSequence>();
  sequence->events.push_back(
      {.frame = 0, .event = MidiEvent::programChange(kChannel, kVibraphone)});
  double partStart = 0;
  for (const Part &part : score.parts) {
    for (const Note &note : part.phrase) {
      const int key = note.key + part.shift + (note.key >= kMelodyFrom ? part.melodyShift : 0);
      const double beat = partStart + note.halfBeat / 2.0;
      sequence->events.push_back({.frame = ticks(beat, score.beatSeconds),
                                  .event = MidiEvent::noteOn(kChannel, key, note.velocity)});
      sequence->events.push_back({.frame = ticks(beat + note.halfBeats / 2.0, score.beatSeconds),
                                  .event = MidiEvent::noteOff(kChannel, key)});
    }
    partStart += part.beats;
  }
  // (in time order, a note's end before another's start at the same time)
  std::stable_sort(
      sequence->events.begin(), sequence->events.end(),
      [](const MidiSequence::Timed &a, const MidiSequence::Timed &b) { return a.frame < b.frame; });
  sequence->frames = ticks(partStart, score.beatSeconds);
  return sequence;
}

} // namespace

std::shared_ptr<const MidiSequence> sequenceOf(Tune tune) {
  // (a person's, from the sounds folder)
  if (const GameSoundSamples::TuneFile *file = GameSoundSamples::fileFor(tune)) {
    auto sequence = std::make_shared<MidiSequence>();
    sequence->events.assign(file->events.begin(), file->events.end());
    sequence->frames = file->length;
    return sequence;
  }
  static const std::array<std::shared_ptr<const MidiSequence>, kTunes> kSequences{
      made(scoreOf(Tune::Title)), made(scoreOf(Tune::Game)), made(scoreOf(Tune::FinalRound)),
      made(scoreOf(Tune::Fanfare))};
  return kSequences[static_cast<std::size_t>(tune)];
}

double secondsOf(Tune tune) {
  if (const GameSoundSamples::TuneFile *file = GameSoundSamples::fileFor(tune))
    return static_cast<double>(file->length) / kTuneTicksPerSecond;
  const Score score = scoreOf(tune);
  return beatsOf(score) * score.beatSeconds;
}

float volumeOf(Tune tune) {
  switch (tune) {
  case Tune::Title:
    return 0.5f;
  case Tune::Game:
  case Tune::FinalRound:
    return 0.35f; // (under the game's sounds)
  case Tune::Fanfare:
    break;
  }
  return 0.6f;
}

} // namespace CosmicHex::Handheld
