// Sounds made in code: each the length it says, peaking at 0.9, starting
// without a click, and the same every time; loops running on from their end
// into their start without a click; a game's small sounds and the
// instrument's note soft (rising gently, little above 3 kHz).
#include <ScratchPadd/Audio/MadeSounds.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <set>
#include <string>
#include <vector>

using namespace ScratchPadd::Audio;

namespace {

struct Made {
  std::string name;
  std::function<std::vector<float>(std::uint32_t)> make;
  float seconds;
};

const std::vector<Made> kSounds = {
    {"chime", MadeSounds::chime, 0.8f},      {"knock", MadeSounds::knock, 0.3f},
    {"blast", MadeSounds::blast, 2.5f},      {"shot", MadeSounds::shot, 0.4f},
    {"zap", MadeSounds::zap, 0.3f},          {"whoosh", MadeSounds::whoosh, 0.8f},
    {"crackle", MadeSounds::crackle, 1.2f},  {"tap", MadeSounds::tap, 0.03f},
    {"refusal", MadeSounds::refusal, 0.16f}, {"rattle", MadeSounds::rattle, 0.18f},
    {"clack", MadeSounds::clack, 0.07f},     {"flick", MadeSounds::flick, 0.09f},
    {"ping", MadeSounds::ping, 0.3f},        {"land", MadeSounds::land, 0.06f},
    {"place", MadeSounds::place, 0.14f},     {"sweep", MadeSounds::sweep, 0.22f},
};

const std::vector<Made> kLoops = {
    {"engine", MadeSounds::engine, 1.0f},
    {"wind", MadeSounds::wind, 2.0f},
};

// How much of a sound's energy is above `hertz` (0 to 1): its spectrum
// worked out directly, each frequency's sum turned by a rotation
float energyAbove(const std::vector<float> &samples, std::uint32_t rate, float hertz) {
  const std::size_t n = samples.size();
  double above = 0, all = 0;
  for (std::size_t k = 0; k <= n / 2; ++k) {
    const double angle = 2 * 3.14159265358979 * static_cast<double>(k) / static_cast<double>(n);
    const double turnCos = std::cos(angle), turnSin = std::sin(angle);
    double re = 0, im = 0, c = 1, s = 0;
    for (const float sample : samples) {
      re += sample * c;
      im -= sample * s;
      const double nextC = c * turnCos - s * turnSin;
      s = s * turnCos + c * turnSin;
      c = nextC;
    }
    const double power = re * re + im * im;
    all += power;
    if (static_cast<double>(k) * rate / static_cast<double>(n) >= hertz)
      above += power;
  }
  return all > 0 ? static_cast<float>(above / all) : 0;
}

// The loudest of a sound's first `seconds`, of its peak
float loudestOfFirst(const std::vector<float> &samples, std::uint32_t rate, float seconds) {
  float peak = 0, first = 0;
  for (std::size_t i = 0; i < samples.size(); ++i) {
    peak = std::max(peak, std::abs(samples[i]));
    if (static_cast<float>(i) < seconds * static_cast<float>(rate))
      first = std::max(first, std::abs(samples[i]));
  }
  return first / peak;
}

// The biggest step from one sample to the next
float biggestStep(const std::vector<float> &samples) {
  float biggest = 0;
  for (std::size_t i = 1; i < samples.size(); ++i)
    biggest = std::max(biggest, std::abs(samples[i] - samples[i - 1]));
  return biggest;
}

} // namespace

TEST(MadeSoundsTest, LengthPeakAndStart) {
  for (const Made &sound : kSounds) {
    const std::vector<float> samples = sound.make(48000);
    EXPECT_EQ(samples.size(), static_cast<std::size_t>(sound.seconds * 48000)) << sound.name;
    float peak = 0;
    for (float sample : samples)
      peak = std::max(peak, std::abs(sample));
    EXPECT_NEAR(peak, 0.9f, 1e-5) << sound.name;
    EXPECT_LT(std::abs(samples[0]), 0.01f) << sound.name << " starts with a click";
    EXPECT_EQ(samples, sound.make(48000)) << sound.name << " differs from one making to the next";
    // At another rate: the same length in seconds
    EXPECT_EQ(sound.make(32728).size(), static_cast<std::size_t>(sound.seconds * 32728))
        << sound.name;
  }
}

// The knock and the blast fade out by their end, so they don't stop with
// a click
TEST(MadeSoundsTest, DieAwayByTheEnd) {
  for (const Made &sound : kSounds) {
    const std::vector<float> samples = sound.make(48000);
    float tail = 0;
    for (std::size_t i = samples.size() - 480; i < samples.size(); ++i)
      tail = std::max(tail, std::abs(samples[i]));
    EXPECT_LT(tail, 0.05f) << sound.name;
  }
}

// A loop is its length, peaks at 0.9 and is the same every time, and its
// end runs into its start with no bigger a step than anywhere within it:
// played looping, there's no click
TEST(MadeSoundsTest, LoopsJoinWithoutAClick) {
  for (const Made &loop : kLoops) {
    const std::vector<float> samples = loop.make(48000);
    EXPECT_EQ(samples.size(), static_cast<std::size_t>(loop.seconds * 48000)) << loop.name;
    float peak = 0;
    for (float sample : samples)
      peak = std::max(peak, std::abs(sample));
    EXPECT_NEAR(peak, 0.9f, 1e-5) << loop.name;
    EXPECT_EQ(samples, loop.make(48000)) << loop.name;
    EXPECT_LE(std::abs(samples.front() - samples.back()), biggestStep(samples)) << loop.name;
  }
}

// A game's small sounds (Cosmic Hex's, at its rate) and the instrument's
// note (its first quarter second, at the DS's rate) are soft: none at more
// than a quarter of its peak in its first half millisecond (no click to
// start), and under an eighth of its energy above 3 kHz (the edge the
// first ones had: a card's flick 80%, a banner's sweep 63%, the dice's
// rattle 20%)
TEST(MadeSoundsTest, AGamesSoundsAreSoft) {
  constexpr std::uint32_t kGameRate = 12000, kNoteRate = 16384;
  const std::set<std::string> games{"tap",  "refusal", "rattle", "clack", "flick",
                                    "ping", "land",    "place",  "sweep"};
  for (const Made &sound : kSounds) {
    if (!games.contains(sound.name))
      continue;
    const std::vector<float> samples = sound.make(kGameRate);
    EXPECT_LT(loudestOfFirst(samples, kGameRate, 0.0005f), 0.25f) << sound.name;
    EXPECT_LT(energyAbove(samples, kGameRate, 3000), 0.125f) << sound.name;
  }
  std::vector<float> note = MadeSounds::note(kNoteRate);
  EXPECT_LT(loudestOfFirst(note, kNoteRate, 0.0005f), 0.25f);
  note.resize(kNoteRate / 4);
  EXPECT_LT(energyAbove(note, kNoteRate, 3000), 0.125f);
}
