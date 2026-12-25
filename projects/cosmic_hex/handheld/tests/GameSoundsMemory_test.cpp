// The game's sounds held to the DS's share of main memory for them
// (PlatformProfile::soundBytes): the samples compiled in, and what the DS's
// AudioPadd keeps for them as counted on a DS (kOnADs), as a computer's
// pointers and library make its own count bigger, each by its own amount.
// The same count made here (SoundsMemory) checks the DS's is still true;
// and loading them through AudioPadd itself (HardwareChannelsAudioPadd, its
// channels silent here), as the app does, copies no samples.
#include "../source/SoundsMemory.hpp"

#include <AudioPadd/HardwareChannelsAudioPadd.hpp>
#include <CosmicHex/Handheld/GameSoundSamples.hpp>
#include <CosmicHex/Handheld/PlatformProfile.hpp>
#include <ScratchPadd/Audio/MadeSoundsImaAdpcm.hpp>
#include <ScratchPadd/MemoryStats.hpp>
#include <ScratchPadd/ScratchPadd.hpp>
#include <ScratchPadd/Testing.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace std::chrono_literals;
using namespace CosmicHex::Handheld;
using Access = ScratchPadd::PaddTestAccess;

namespace {

// What a DS keeps for the sounds: 1,012 bytes, counted on it by the -bench
// build in melonDS 1.1 (2026-12-24). To count again, run it and read its
// first lines, "sounds keep" (in melonDS or on a DS: it's the allocator's
// own count, so an emulator's is as good):
//   bazel run //projects/cosmic_hex/ds:cosmic-hex-ds-bench
constexpr SoundsMemory::Kept kOnADs{.sounds = 12, .bytes = 1012, .blocks = 13};

// The most that can be on a computer: its pointers and sizes twice a DS's,
// and each block rounded up to the next 16 bytes
constexpr std::int64_t mostHere() { return 2 * kOnADs.bytes + 16 * kOnADs.blocks; }

// Sends the sounds, as ScreenPadd does
class Loader : public ScratchPadd::Base {
public:
  Loader(ScratchPadd::System *system) : Base(system) {
    receive<ScratchPadd::Audio::SoundLoaded>([this](const ScratchPadd::Audio::SoundLoaded &loaded) {
      if (loaded.ok)
        ++loaded_;
    });
  }
  std::string name() override { return "Loader"; }
  ScratchPadd::ControlValueMap generateControls() override { return {}; }
  template <typename Message> void send(const Message &message) {
    ASSERT_TRUE(
        Access::sendTo(*this, Access::addressOf<HardwareChannelsAudioPadd>(*this), message));
  }
  int loaded() const { return loaded_; }

private:
  std::atomic<int> loaded_{0};
};

std::size_t instrumentBytes() {
  return ScratchPadd::Audio::MadeSoundsImaAdpcm::note().size() +
         ScratchPadd::Audio::MadeSoundsImaAdpcm::knock().size();
}

template <typename Condition> bool eventually(Condition condition) {
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (!condition()) {
    if (std::chrono::steady_clock::now() > deadline)
      return false;
    std::this_thread::sleep_for(1ms);
  }
  return true;
}

} // namespace

// The budget held to a DS's own count: the samples (the same bytes
// everywhere) and what AudioPadd keeps for them there
TEST(GameSoundsMemoryTest, TheSoundsFitTheDsShareOfMemory) {
  const std::int64_t samples = static_cast<std::int64_t>(GameSoundSamples::bytes()) +
                               static_cast<std::int64_t>(instrumentBytes());
  std::printf("the game's sounds: %zu bytes of samples, the instrument's %zu, compiled in; on a DS "
              "AudioPadd keeps %lld bytes for them; in all %lld of its %zu\n",
              GameSoundSamples::bytes(), instrumentBytes(), static_cast<long long>(kOnADs.bytes),
              static_cast<long long>(kOnADs.bytes + samples), kDsProfile.soundBytes);
  EXPECT_LE(kOnADs.bytes + samples, static_cast<std::int64_t>(kDsProfile.soundBytes));
}

// The DS's count still true: the same count here has as many sounds, in no
// more blocks, and is no bigger than the DS's can come to on a computer. If
// this fails, AudioPadd keeps more than when the DS's was taken (more
// sounds, a copy of one's samples, a bigger Sound): take it again
TEST(GameSoundsMemoryTest, TheDsCountIsStillTrue) {
  ASSERT_TRUE(ScratchPadd::MemoryStats::linked());
  const SoundsMemory::Kept here = SoundsMemory::count();
  std::printf("here: %lld bytes for %d sounds in %lld blocks, of at most %lld\n",
              static_cast<long long>(here.bytes), here.sounds, static_cast<long long>(here.blocks),
              static_cast<long long>(mostHere()));
  EXPECT_EQ(here.sounds, kOnADs.sounds) << "count them on a DS again (kOnADs)";
  EXPECT_LE(here.blocks, kOnADs.blocks) << "count them on a DS again (kOnADs)";
  EXPECT_LE(here.bytes, mostHere()) << "count them on a DS again (kOnADs)";
}

// Loaded as the app loads them, through AudioPadd's messages: no copies
// made on the way
TEST(GameSoundsMemoryTest, LoadingThroughAudioPaddKeepsNoCopies) {
  ASSERT_TRUE(ScratchPadd::MemoryStats::linked());
  // (not its recording, whose own list of what it's asked grew the count)
  HardwareChannelsAudioPadd::channelsFactory() = [] {
    return std::make_unique<SoundsMemory::SilentChannels>();
  };
  ScratchPadd::SystemImplementation<HardwareChannelsAudioPadd, Loader> system;
  system.instantiate();
  std::thread mainThread([&] { system.start(); });
  system.waitForStart();
  auto &loader = *std::get<std::unique_ptr<Loader>>(system.workers());
  auto &audio = *std::get<std::unique_ptr<HardwareChannelsAudioPadd>>(system.workers());
  const auto settled = [&] {
    return eventually([&] { return loader.pendingWorkCount() + audio.pendingWorkCount() == 0; });
  };
  ASSERT_TRUE(settled());
  std::vector<ScratchPadd::Audio::LoadSoundImaAdpcm> loads;
  for (const GameSoundSamples::Rendered &sound : GameSoundSamples::all())
    loads.push_back({.name = std::string(sound.name), .bytes = sound.bytes, .rate = sound.rate});
  std::int64_t kept = 0;
  {
    ScratchPadd::MemoryStats::Reader reader;
    const std::int64_t before = reader.take().all.inUse;
    for (const auto &load : loads)
      loader.send(load);
    ASSERT_TRUE(eventually([&] { return loader.loaded() == static_cast<int>(loads.size()); }));
    loader.send(
        ScratchPadd::Audio::PlayMidiEvent{ScratchPadd::Audio::MidiEvent::noteOn(0, 60, 100)});
    ASSERT_TRUE(settled());
    kept = reader.take().all.inUse - before;
  }
  system.stop();
  mainThread.join();
  // (the samples are in the program, compiled in, and played from there:
  // AudioPadd keeps only their names and voices, as SoundsMemory counts)
  std::printf("loaded through AudioPadd: %lld bytes kept\n", static_cast<long long>(kept));
  RecordProperty("sound_bytes_kept", std::to_string(kept));
  EXPECT_LE(kept, mostHere()); // (no copies)
}
