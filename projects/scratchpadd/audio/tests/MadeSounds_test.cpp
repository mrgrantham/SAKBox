// Sounds made in code: each the length it says, peaking at 0.9, starting
// without a click, and the same every time; loops running on from their end
// into their start without a click; a game's small sounds and the
// instrument's note soft (rising gently, little above 3 kHz).
#include <ScratchPadd/Audio/MadeSounds.hpp>

#include "SoundMeasures.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace ScratchPadd::Audio;
using SoundMeasures::energyAbove;

namespace {

struct Made {
  std::string name;
  std::function<std::vector<float>(std::uint32_t)> make;
  float seconds;
};

const std::vector<Made> kSounds = {
    {"chime", MadeSounds::chime, 0.8f},
    {"knock", MadeSounds::knock, 0.3f},
    {"blast", MadeSounds::blast, 2.5f},
    {"shot", MadeSounds::shot, 0.4f},
    {"zap", MadeSounds::zap, 0.3f},
    {"whoosh", MadeSounds::whoosh, 0.8f},
    {"crackle", MadeSounds::crackle, 1.2f},
    {"tap", MadeSounds::tap, 0.03f},
    {"refusal", MadeSounds::refusal, 0.16f},
    {"rattle", MadeSounds::rattle, 0.13f},
    {"clack", MadeSounds::clack, 0.04f},
    {"softClack", MadeSounds::softClack, 0.04f},
    {"hardClack", MadeSounds::hardClack, 0.04f},
    {"flick", MadeSounds::flick, 0.09f},
    {"ping", MadeSounds::ping, 0.3f},
    {"land", MadeSounds::land, 0.06f},
    {"place", MadeSounds::place, 0.14f},
    {"sweep", MadeSounds::sweep, 0.22f},
    {"drips", MadeSounds::drips, 0.62f},
    {"flame", MadeSounds::flame, 0.5f},
    {"glass", MadeSounds::glass, 0.75f},
    {"plucks", MadeSounds::plucks, 0.5f},
    {"stones", MadeSounds::stones, 0.62f},
    {"runUp", MadeSounds::runUp, 0.48f},
};

const std::vector<Made> kLoops = {
    {"engine", MadeSounds::engine, 1.0f},
    {"wind", MadeSounds::wind, 2.0f},
};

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
  const std::set<std::string> games{"tap",   "refusal", "rattle", "softClack", "clack", "hardClack",
                                    "flick", "ping",    "land",   "place",     "sweep", "drips",
                                    "flame", "glass",   "plucks", "stones",    "runUp"};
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

// Every sound and loop here made by its name (AudioPadd's LoadMadeSound,
// the build's render_made_sounds), as its own function makes it; nothing
// for a name that isn't one
TEST(MadeSoundsTest, MadeByName) {
  for (const std::vector<Made> *all : {&kSounds, &kLoops})
    for (const Made &sound : *all)
      EXPECT_EQ(MadeSounds::made(sound.name, 12000), sound.make(12000)) << sound.name;
  EXPECT_EQ(MadeSounds::made("note", 16384), MadeSounds::note(16384));
  EXPECT_TRUE(MadeSounds::made("no such sound", 12000).empty());
}

// The things a sound is made of are each heard: this many swells, one after
// another (drops, glass rings, plucks, stones), where they should come
TEST(MadeSoundsTest, EachPartOfASoundIsHeard) {
  constexpr std::uint32_t kRate = 48000;
  struct Parts {
    std::vector<float> (*make)(std::uint32_t);
    std::vector<float> at; // (seconds)
  };
  for (const Parts &parts : {Parts{MadeSounds::drips, {0.10f, 0.20f, 0.29f, 0.42f}},
                             Parts{MadeSounds::glass, {0.03f, 0.15f, 0.27f, 0.39f}},
                             Parts{MadeSounds::plucks, {0.02f, 0.11f, 0.20f}},
                             Parts{MadeSounds::stones, {0.01f, 0.27f, 0.34f, 0.41f, 0.50f}},
                             Parts{MadeSounds::runUp, {0.035f, 0.07f, 0.11f}}}) {
    const std::vector<float> samples = parts.make(kRate);
    // (the loudest in the 6 ms before a part starts, and in its first 15)
    const auto loudest = [&](float from, float seconds) {
      const auto first = static_cast<std::size_t>(from * kRate);
      const auto last = first + static_cast<std::size_t>(seconds * kRate);
      float peak = 0;
      for (std::size_t i = first; i < last; ++i)
        peak = std::max(peak, std::abs(samples[i]));
      return peak;
    };
    for (const float at : parts.at)
      EXPECT_GT(loudest(at, 0.015f), 1.15f * loudest(at - 0.006f, 0.006f)) << "the one at " << at;
  }
}

// The game's sounds made at a mixer's rate are the same sounds as at the
// DS's 12 kHz: their noise as loud beside their rings (white noise
// spreads over a wider band at a higher rate), so the energy below 2 kHz
// is within a decibel or so
TEST(MadeSoundsTest, TheSameSoundAtAnyRate) {
  const auto lowEnergy = [](const char *name, std::uint32_t rate) {
    const std::vector<float> samples = MadeSounds::made(name, rate);
    double all = 0;
    for (const float sample : samples)
      all += static_cast<double>(sample) * sample;
    return (1 - energyAbove(samples, rate, 2000)) * all / rate;
  };
  for (const char *name : {"tap", "flick", "land", "place", "sweep", "rattle", "clack"}) {
    const double ratio = lowEnergy(name, 48000) / lowEnergy(name, 12000);
    EXPECT_NEAR(10 * std::log10(ratio), 0, 1.5) << name;
  }
  // (and at a 3DS's mixer's, those a DS doesn't carry)
  for (const char *name : {"flame", "plucks"}) {
    const double ratio = lowEnergy(name, 48000) / lowEnergy(name, 32728);
    EXPECT_NEAR(10 * std::log10(ratio), 0, 0.5) << name;
  }
}

// A die's knock is a knock, not a beep: most of its energy within 15 ms
// (the first clack's 2.2 kHz rang on for 30), and a harder hit brighter:
// more of its energy above its body the harder it hits (wood's 1.5 kHz,
// felt's 600 Hz: the felt keeps it low)
TEST(MadeSoundsTest, ADiesKnockIsShortAndBrighterTheHarder) {
  constexpr std::uint32_t kRate = 48000;
  const std::pair<const MadeSounds::DiceTable *, float> kTables[] = {
      {&MadeSounds::kWoodenTable, 1500}, {&MadeSounds::kFeltTray, 600}};
  for (const auto &[table, body] : kTables) {
    double brightness = -1;
    for (const MadeSounds::Hit hit :
         {MadeSounds::Hit::Soft, MadeSounds::Hit::Firm, MadeSounds::Hit::Hard}) {
      const std::vector<float> knock = MadeSounds::dieKnock(kRate, *table, hit);
      double all = 0, first = 0;
      for (std::size_t i = 0; i < knock.size(); ++i) {
        const double energy = static_cast<double>(knock[i]) * knock[i];
        all += energy;
        if (i < kRate * 15 / 1000)
          first += energy;
      }
      EXPECT_GT(first / all, 0.9) << static_cast<int>(hit);
      const double above = energyAbove(knock, kRate, body);
      EXPECT_GT(above, brightness) << static_cast<int>(hit);
      brightness = above;
    }
  }
}

// The game's dice are plastic dice on a felt tray (the owner's pick): its
// knocks are kFeltTray's, duller than the wooden table's (less of their
// energy above 1 kHz, a firm hit's under a fifth), and its throw is the
// same plastic dice shaken in the hand
TEST(MadeSoundsTest, TheGamesDiceAreOnAFeltTray) {
  constexpr std::uint32_t kRate = 12000;
  using MadeSounds::Hit;
  EXPECT_EQ(MadeSounds::softClack(kRate),
            MadeSounds::dieKnock(kRate, MadeSounds::kFeltTray, Hit::Soft));
  EXPECT_EQ(MadeSounds::clack(kRate),
            MadeSounds::dieKnock(kRate, MadeSounds::kFeltTray, Hit::Firm));
  EXPECT_EQ(MadeSounds::hardClack(kRate),
            MadeSounds::dieKnock(kRate, MadeSounds::kFeltTray, Hit::Hard));
  EXPECT_EQ(MadeSounds::rattle(kRate), MadeSounds::diceShaken(kRate, MadeSounds::kFeltTray));
  EXPECT_EQ(MadeSounds::diceShaken(kRate, MadeSounds::kFeltTray),
            MadeSounds::diceShaken(kRate, MadeSounds::kWoodenTable)); // (the same dice shaken)
  for (const Hit hit : {Hit::Soft, Hit::Firm, Hit::Hard}) {
    const double felt =
        energyAbove(MadeSounds::dieKnock(kRate, MadeSounds::kFeltTray, hit), kRate, 1000);
    const double wood =
        energyAbove(MadeSounds::dieKnock(kRate, MadeSounds::kWoodenTable, hit), kRate, 1000);
    EXPECT_LT(felt, wood) << static_cast<int>(hit);
  }
  EXPECT_LT(energyAbove(MadeSounds::clack(kRate), kRate, 1000), 0.2);
}
