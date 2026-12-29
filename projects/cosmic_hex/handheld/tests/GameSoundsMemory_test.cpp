// The game's sounds, a person's from the sounds folder with them, held to
// each platform's share of main memory for them (SoundBudget).
//
// A DS's: the samples compiled in, and what its AudioPadd keeps for them as
// counted on a DS (kOnADs), as a computer's pointers and library make its
// own count bigger, each by its own amount. The same count made here
// (SoundsMemory) checks the DS's is still true; and loading them through
// AudioPadd itself (HardwareChannelsAudioPadd, its channels silent here), as
// the app does, copies no samples.
//
// The 3DS's and a desktop's: the sounds loaded into the mixer as the app
// loads them, at each one's rate, and what it keeps for them counted.
#include "../source/SoundsMemory.hpp"
#include "../tools/sounds_folder/PackSounds.hpp"

#include <AudioPadd/HardwareChannelsAudioPadd.hpp>
#include <CosmicHex/Handheld/GameSoundSamples.hpp>
#include <CosmicHex/Handheld/PlatformProfile.hpp>
#include <CosmicHex/Handheld/SoundBudget.hpp>
#include <ScratchPadd/Audio/Engine.hpp>
#include <ScratchPadd/Audio/MadeSounds.hpp>
#include <ScratchPadd/Audio/MadeSoundsImaAdpcm.hpp>
#include <ScratchPadd/Audio/Output.hpp>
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

// What a DS keeps for the sounds: 1,044 bytes. Counted on it by the -bench
// build in melonDS 1.1 (2026-12-24) it was 1,012; a voice has grown by 32
// since, for its tag and its fade (StopTagged). Those 32 are worked out, not
// counted: a voice's node in its map is 128 bytes by the DS's compiler, where
// it was 96, and newlib's malloc gives 4 less than the next multiple of 8 past
// 4 more (so 132, where it was 100). To count again, run it and read its first
// lines, "sounds keep" (in melonDS or on a DS: it's the allocator's own count,
// so an emulator's is as good):
//   bazel run //projects/cosmic_hex/ds:cosmic-hex-ds-bench
constexpr SoundsMemory::Kept kOnADs{.sounds = 12, .bytes = 1044, .blocks = 13};

#if defined(__APPLE__)
// ...and what the same count comes to on a Mac. mostHere() allows for any
// computer's library, so hundreds of bytes more would pass it; past this one,
// something AudioPadd keeps has grown, and most likely on a DS too
constexpr std::int64_t kOnAMac = 1696;
#endif

// ...and so what it keeps for any sounds (as the packer counts it, before
// there's a game to count: SoundBudget)
SoundsMemory::Kept keptOnADs(const GameSoundSamples::Pack &pack) {
  SoundsMemory::Kept kept{.sounds = 0, .bytes = SoundBudget::kDsKeepsForAVoice, .blocks = 1};
  for (const GameSoundSamples::Rendered &sound : pack.sounds) {
    ++kept.sounds;
    kept.bytes += static_cast<std::int64_t>(SoundBudget::dsKeepsFor(sound.name.size()));
    kept.blocks += sound.name.size() > 15 ? 2 : 1;
  }
  return kept;
}

// The most that can be on a computer: its pointers and sizes twice a DS's,
// and each block rounded up to the next 16 bytes
std::int64_t mostHere(const SoundsMemory::Kept &onADs) {
  return 2 * onADs.bytes + 16 * onADs.blocks;
}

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
  GameSoundSamples::use(GameSoundSamples::Packs::kDs);
  const std::int64_t samples = static_cast<std::int64_t>(GameSoundSamples::bytes()) +
                               static_cast<std::int64_t>(instrumentBytes());
  const std::int64_t kept = keptOnADs(GameSoundSamples::pack()).bytes;
  std::printf("the game's sounds: %zu bytes of samples, the instrument's %zu, compiled in; on a DS "
              "AudioPadd keeps %lld bytes for them; in all %lld of its %zu\n",
              GameSoundSamples::bytes(), instrumentBytes(), static_cast<long long>(kept),
              static_cast<long long>(kept + samples), kDsProfile.soundBytes);
  EXPECT_LE(kept + samples, static_cast<std::int64_t>(kDsProfile.soundBytes));
}

// The DS's count still true: the same count here has as many sounds, in no
// more blocks, and is no bigger than the DS's can come to on a computer. If
// this fails, AudioPadd keeps more than when the DS's was taken (more
// sounds, a copy of one's samples, a bigger Sound): take it again
TEST(GameSoundsMemoryTest, TheDsCountIsStillTrue) {
  ASSERT_TRUE(ScratchPadd::MemoryStats::linked());
  GameSoundSamples::use(GameSoundSamples::Packs::kMade); // (as counted)
  const SoundsMemory::Kept here = SoundsMemory::count();
  std::printf("here: %lld bytes for %d sounds in %lld blocks, of at most %lld\n",
              static_cast<long long>(here.bytes), here.sounds, static_cast<long long>(here.blocks),
              static_cast<long long>(mostHere(kOnADs)));
  EXPECT_EQ(here.sounds, kOnADs.sounds) << "count them on a DS again (kOnADs)";
  EXPECT_LE(here.blocks, kOnADs.blocks) << "count them on a DS again (kOnADs)";
  EXPECT_LE(here.bytes, mostHere(kOnADs)) << "count them on a DS again (kOnADs)";
#if defined(__APPLE__)
  EXPECT_LE(here.bytes, kOnAMac) << "count them on a DS again (kOnADs), then here (kOnAMac)";
#endif
  const SoundsMemory::Kept worked = keptOnADs(GameSoundSamples::pack());
  EXPECT_EQ(worked.bytes, kOnADs.bytes) << "SoundBudget's dsKeepsFor";
  EXPECT_EQ(worked.blocks, kOnADs.blocks);
}

// Loaded as the app loads them, through AudioPadd's messages: no copies
// made on the way
TEST(GameSoundsMemoryTest, LoadingThroughAudioPaddKeepsNoCopies) {
  ASSERT_TRUE(ScratchPadd::MemoryStats::linked());
  GameSoundSamples::use(GameSoundSamples::Packs::kDs);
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
  EXPECT_LE(kept, mostHere(keptOnADs(GameSoundSamples::pack()))); // (no copies)
}

namespace {

// How far this computer's allocator rounds a block of `floats` up (a Mac's
// gives big ones whole pages, 16 KB each; a console's doesn't)
std::int64_t roundedUp(std::size_t floats) {
  ScratchPadd::MemoryStats::Reader reader;
  const std::int64_t before = reader.take().all.inUse;
  const std::vector<float> block(floats);
  return reader.take().all.inUse - before - static_cast<std::int64_t>(floats * sizeof(float));
}

// What the mixer at `rate` keeps for `pack`'s sounds, loaded as ScreenPadd
// loads them there (each made at its rate, or a person's in 16 bits), less
// what this computer's allocator rounds them up by
std::int64_t keptByTheMixer(const GameSoundSamples::Pack &pack, std::uint32_t rate) {
  namespace Audio = ScratchPadd::Audio;
  Audio::OfflineOutput output(rate);
  Audio::Engine engine(output);
  std::int64_t rounding = 0;
  ScratchPadd::MemoryStats::Reader reader;
  const std::int64_t before = reader.take().all.inUse;
  for (const GameSoundSamples::Rendered &sound : pack.sounds) {
    std::vector<float> samples;
    if (sound.file())
      for (const std::int16_t sample : GameSoundSamples::samples(sound))
        samples.push_back(static_cast<float>(sample) / 32768);
    else
      samples = Audio::MadeSounds::made(sound.name, rate);
    EXPECT_TRUE(engine
                    .loadSamples(std::string(sound.name), samples.data(), samples.size(),
                                 sound.file() ? sound.rate : rate, 1)
                    .error.empty())
        << sound.name;
    rounding += roundedUp(samples.size()); // (one channel)
  }
  return reader.take().all.inUse - before - rounding;
}

} // namespace

// The 3DS's megabyte, and a desktop's one and a half: held by what the mixer
// itself keeps, which is never more than the packer reckons (nor less by more
// than a few KB), so that it's right about a person's files too
TEST(GameSoundsMemoryTest, TheMixersSoundsFitTheirShares) {
  ASSERT_TRUE(ScratchPadd::MemoryStats::linked());
  using CosmicHex::SoundsFolder::Platform;
  struct On {
    const char *name;
    const GameSoundSamples::Pack *pack;
    Platform platform;
    std::uint32_t rate;
    std::size_t share;
  };
  for (const On &on : {On{"a 3DS", &GameSoundSamples::Packs::kThreeDs, Platform::ThreeDs,
                          SoundBudget::kThreeDsRate, kThreeDsProfile.soundBytes},
                       On{"a desktop", &GameSoundSamples::Packs::kDesktop, Platform::Desktop,
                          SoundBudget::kDesktopRate, SoundBudget::kDesktopBytes}}) {
    const std::int64_t kept = keptByTheMixer(*on.pack, on.rate);
    std::printf("on %s the mixer keeps %lld bytes for the game's sounds, of %zu\n", on.name,
                static_cast<long long>(kept), on.share);
    EXPECT_LE(kept, static_cast<std::int64_t>(on.share)) << on.name;
    std::vector<std::string> problems;
    const auto made = CosmicHex::SoundsFolder::pack(on.platform, {}, problems);
    std::vector<GameSoundSamples::Rendered> sounds;
    sounds.reserve(made.sounds.size());
    for (const auto &sound : made.sounds)
      sounds.push_back({.name = sound.name, .bytes = sound.bytes, .rate = sound.rate});
    const std::int64_t own = keptByTheMixer({.sounds = sounds}, on.rate);
    EXPECT_LE(own, static_cast<std::int64_t>(made.takes)) << on.name;
    EXPECT_GE(own, static_cast<std::int64_t>(made.takes) - 4096) << on.name;
  }
}
