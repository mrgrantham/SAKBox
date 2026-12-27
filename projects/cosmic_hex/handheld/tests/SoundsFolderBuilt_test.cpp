// The sounds folder as it's built, from files to a program: a folder of test
// files (made in code: write_test_sounds) packed by the build for a DS and
// a 3DS and compiled in here, as the game's own folder is
#include "SoundTestFiles.hpp"
#include "sounds_folder/TestSounds.hpp"

#include <CosmicHex/Handheld/GameSoundSamples.hpp>
#include <CosmicHex/Handheld/GameSounds.hpp>
#include <CosmicHex/Handheld/GameTunes.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <iterator>
#include <string>
#include <vector>

using namespace CosmicHex::Handheld;
using SoundTestFiles::strengthAt;

namespace {

// `moment`'s sound now is `tone`, at `rate`, and what's played there
void expectHeard(SoundMoment moment, std::string_view file, std::uint32_t rate) {
  const TestSounds::Tone *tone = TestSounds::named(file);
  ASSERT_NE(tone, nullptr);
  GameSounds sounds;
  std::string sent;
  sounds.setSend([&](const auto &play) { sent = play.name; });
  sounds.play(moment, 0);
  const GameSoundSamples::Rendered *sound = GameSoundSamples::find(sent);
  ASSERT_NE(sound, nullptr) << sent;
  EXPECT_TRUE(sound->file()) << sent;
  EXPECT_EQ(sound->rate, rate);
  EXPECT_NEAR(GameSoundSamples::seconds(*sound), tone->seconds, 0.001);
  std::vector<std::int16_t> samples = GameSoundSamples::samples(*sound);
  samples.resize(samples.size() * 9 / 10); // (before it fades)
  EXPECT_NEAR(strengthAt(tone->hertz, samples, rate, 32767), 0.5, 0.05);
}

// The title's tune is the test's: its keys, half a second apart
void expectTune() {
  std::vector<int> keys;
  const auto title = sequenceOf(Tune::Title); // (kept while it's gone through)
  for (const auto &timed : title->events)
    if (timed.event.kind() == ScratchPadd::Audio::MidiEvent::NoteOn) {
      EXPECT_EQ(timed.frame, keys.size() * kTuneTicksPerSecond / 2);
      keys.push_back(timed.event.data1);
    }
  EXPECT_EQ(keys,
            std::vector<int>(std::begin(TestSounds::kTuneKeys), std::end(TestSounds::kTuneKeys)));
}

} // namespace

TEST(SoundsFolderBuiltTest, OnADs) {
  GameSoundSamples::use(GameSoundSamples::Packs::kDs);
  expectHeard(SoundMoment::DiceThrow, "dice-throw.ds.wav", 12000);
  expectHeard(SoundMoment::Banner, "banner.wav", 12000);
  EXPECT_EQ(GameSoundSamples::find("tap"), nullptr);    // (nothing plays it now)
  EXPECT_NE(GameSoundSamples::find("rattle"), nullptr); // (the home die spun does)
  expectTune();
}

TEST(SoundsFolderBuiltTest, OnA3ds) {
  GameSoundSamples::use(GameSoundSamples::Packs::kThreeDs);
  expectHeard(SoundMoment::DiceThrow, "dice-throw.wav", 32728);
  expectHeard(SoundMoment::Banner, "banner.wav", 32728);
  expectTune();
}
