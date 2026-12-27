// A person's MIDI file read: its times by its tempos, its tracks together, a
// rest at its end kept, what's wrong with one said and none of its sizes
// trusted; and how many of its notes ring or are held at once
#include "SoundTestFiles.hpp"

#include <ScratchPadd/Audio/SoundFiles/TuneFile.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

using namespace ScratchPadd::Audio::SoundFiles;
using ScratchPadd::Audio::MidiEvent;
using SoundTestFiles::Bytes;
using SoundTestFiles::Midi;

namespace {

constexpr std::uint32_t kTicks = 1000; // (a second's)
constexpr double kMostSeconds = 600;

Tune readOk(const Midi &midi) {
  std::string problem;
  const auto tune = readTune(midi.bytes(), kTicks, kMostSeconds, problem);
  EXPECT_TRUE(tune) << problem;
  return tune.value_or(Tune{});
}

void expectProblem(const Bytes &file, const std::string &words) {
  std::string problem;
  EXPECT_FALSE(readTune(file, kTicks, kMostSeconds, problem));
  EXPECT_NE(problem.find(words), std::string::npos) << problem;
}

// Middle C for a beat (480 ticks: 0x83 0x60), and the E above it, a beat on
const Bytes kTwoNotes{0x00, 0x90, 60, 100, 0x83, 0x60, 0x80, 60, 0,
                      0x00, 0x90, 64, 80,  0x83, 0x60, 0x80, 64, 0};

} // namespace

TEST(TuneFileTest, NotesAtTheirTimes) {
  const Tune tune = readOk({.tracks = {kTwoNotes}});
  ASSERT_EQ(tune.events.size(), 4u);
  EXPECT_EQ(tune.events[0].frame, 0u);
  EXPECT_EQ(tune.events[0].event.data1, 60);
  EXPECT_EQ(tune.events[0].event.data2, 100);
  EXPECT_EQ(tune.events[1].frame, 500u); // (a beat at 120 a minute)
  EXPECT_EQ(tune.events[2].frame, 500u);
  EXPECT_EQ(tune.events[3].frame, 1000u);
  ASSERT_EQ(startsOf(tune).size(), 2u);
  EXPECT_EQ(startsOf(tune)[1].event.data1, 64);
}

// Its tempo in a track of its own, changing on the way; a status byte left
// out; and the tracks' events in one order
TEST(TuneFileTest, TracksAndTempos) {
  const Bytes tempos{0x00, 0xFF, 0x51, 3,    0x0F, 0x42, 0x40,        // a beat a second
                     0x83, 0x60, 0xFF, 0x51, 3,    0x03, 0xD0, 0x90}; // a quarter, from beat 1
  const Bytes high{0x00, 0x91, 72, 90, 0x83, 0x60, 72, 0, 0x83, 0x60, 74, 90, 0x83, 0x60, 74, 0};
  const Tune tune = readOk({.tracks = {tempos, kTwoNotes, high}});
  std::vector<std::pair<std::uint32_t, int>> starts;
  for (const auto &one : startsOf(tune))
    starts.emplace_back(one.frame, one.event.data1);
  EXPECT_EQ(starts,
            (std::vector<std::pair<std::uint32_t, int>>{{0, 60}, {0, 72}, {1000, 64}, {1250, 74}}));
  EXPECT_EQ(tune.events.back().frame, 1500u);
}

// A rest at the end is the tune's: where a loop comes round
TEST(TuneFileTest, ARestAtTheEndIsKept) {
  EXPECT_EQ(readOk({.tracks = {kTwoNotes}}).length, 1001u); // (past its last event)
  EXPECT_EQ(readOk({.tracks = {kTwoNotes}, .restAtEnd = {0x87, 0x40}}).length, 2000u);
}

TEST(TuneFileTest, WhatsWrongIsSaid) {
  expectProblem({}, "isn't a MIDI file");
  expectProblem({'R', 'I', 'F', 'F', 1, 2, 3, 4}, "isn't a MIDI file");
  expectProblem({'M', 'T', 'h', 'd', 0, 0, 0, 6, 0}, "cut short");
  expectProblem(Midi{.tracks = {kTwoNotes}, .format = 2}.bytes(), "format 2");
  expectProblem(Midi{.tracks = {kTwoNotes}, .division = 0xE728}.bytes(), "frames of film");
  expectProblem(Midi{.tracks = {kTwoNotes}, .division = 0}.bytes(), "frames of film");
  expectProblem(Midi{.tracks = {{}}}.bytes(), "has no notes");
  expectProblem(Midi{.tracks = {kTwoNotes}, .saysTracks = 3}.bytes(), "says it has 3 tracks");
  for (const std::uint32_t says : {100u, 0x7FFFFFFFu, 0xFFFFFFFFu})
    expectProblem(Midi{.tracks = {kTwoNotes}, .saysTrackBytes = says}.bytes(), "cut short");
  expectProblem(Midi{.tracks = {{0x00, 60, 100}}}.bytes(), "track 1 is damaged");
  expectProblem(Midi{.tracks = {{0x00, 0x90, 60, 200}}}.bytes(), "track 1 is damaged");
  // (the longest wait there can be, five times over: years, at the slowest)
  Bytes slow{0x00, 0xFF, 0x51, 3, 0xFF, 0xFF, 0xFF};
  for (int i = 0; i < 5; ++i)
    slow.insert(slow.end(), {0xFF, 0xFF, 0xFF, 0x7F, 0x90, 60, 100});
  expectProblem(Midi{.tracks = {slow}, .division = 1}.bytes(), "minutes long");
  // (10:29, at a beat a second: a little over never reads as if it weren't)
  Bytes over{0x00, 0xFF, 0x51, 3, 0x0F, 0x42, 0x40, 0x00, 0x90, 60, 100};
  over.insert(over.end(), {0x84, 0x75, 0x80, 60, 0}); // (629 beats)
  expectProblem(Midi{.tracks = {over}, .division = 1}.bytes(),
                "is 10.5 minutes long, and a tune can be 10 at most");
}

// Cut at each byte, and each byte changed: read or refused with a reason,
// nothing past its end touched (--config=asan-ubsan says if so)
TEST(TuneFileTest, CutAndCorruptFiles) {
  const Bytes sysex{0x00, 0xF0, 3, 1, 2, 0xF7, 0x00, 0xC0, 11, 0x00, 0xE0, 0, 64};
  const Bytes whole = Midi{.tracks = {sysex, kTwoNotes}}.bytes();
  const auto tried = [](const Bytes &file) {
    std::string problem;
    const auto tune = readTune(file, kTicks, kMostSeconds, problem);
    EXPECT_EQ(tune.has_value(), problem.empty());
    if (tune) {
      EXPECT_LE(tune->events.size(), file.size());
      EXPECT_TRUE(
          std::ranges::is_sorted(tune->events, {}, [](const auto &one) { return one.frame; }));
      EXPECT_GT(tune->length, tune->events.back().frame);
    }
  };
  tried(whole);
  for (std::size_t size = 0; size < whole.size(); ++size)
    tried(Bytes(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(size)));
  for (std::size_t at = 0; at < whole.size(); ++at)
    for (int value = 0; value < 256; ++value) {
      Bytes changed = whole;
      changed[at] = static_cast<std::uint8_t>(value);
      tried(changed);
    }
}

// Notes ringing out by themselves, as a DS's do, the last time round's still
// there as a loop starts; and notes held, as an instrument plays them
TEST(TuneFileTest, HowManyAtOnce) {
  // (a chord of three at 0, let go at half a second, and a note at one)
  const Tune tune = readOk(
      {.tracks = {{0x00, 0x90, 60, 100,  0x00, 64, 100,  0x00, 67, 100, 0x83, 0x60, 60, 0,
                   0x00, 64,   0,  0x00, 67,   0,  0x83, 0x60, 72, 100, 0x83, 0x60, 72, 0}}});
  EXPECT_EQ(mostHeld(tune).notes, 3);
  EXPECT_EQ(mostRinging(tune, 900, false).notes, 3);
  EXPECT_EQ(mostRinging(tune, 1100, false).notes, 4);
  EXPECT_EQ(mostRinging(tune, 1100, false).at, 1000u);
  EXPECT_EQ(mostRinging(tune, 900, true).notes, 4); // (the note at 1 s, as it starts over at 1.5)
}

// A short loop comes round many times while one note rings, and each time's
// note is there
TEST(TuneFileTest, AShortLoopRingsOverItself) {
  // (a tenth of a second: a note as it starts, and one halfway)
  const Tune one = readOk({.tracks = {{0x00, 0x90, 60, 100, 48, 60, 0}}, .restAtEnd = {48}});
  ASSERT_EQ(one.length, 100u);
  EXPECT_EQ(mostRinging(one, 1500, true).notes, 15);
  EXPECT_EQ(mostRinging(one, 1501, true).notes, 16);
  EXPECT_EQ(mostRinging(one, 1500, false).notes, 1);
  const Tune two = readOk(
      {.tracks = {{0x00, 0x90, 60, 100, 48, 64, 100, 24, 60, 0, 0, 64, 0}}, .restAtEnd = {24}});
  ASSERT_EQ(two.length, 100u);
  EXPECT_EQ(mostRinging(two, 120, true).notes, 3); // (two of one, one of the other)
  EXPECT_EQ(mostRinging(two, 1500, true).notes, 30);
}
