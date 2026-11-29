// The game's sounds in the DS's AudioPadd (HardwareChannelsAudioPadd, its
// channels a recording on the Mac), loaded as the app loads them
// (ScreenPadd::prepare: LoadSoundPcm16 each), the main memory it keeps for
// them measured by the counting allocator and held to the DS's share for
// sound (PlatformProfile::soundBytes). The instrument (MIDI's note and
// knock) isn't loaded: the game plays no MIDI yet.
#include <AudioPadd/HardwareChannelsAudioPadd.hpp>
#include <CosmicHex/Handheld/GameSoundSamples.hpp>
#include <CosmicHex/Handheld/PlatformProfile.hpp>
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
  void load(const ScratchPadd::Audio::LoadSoundPcm16 &sound) {
    ASSERT_TRUE(Access::sendTo(*this, Access::addressOf<HardwareChannelsAudioPadd>(*this), sound));
  }
  int loaded() const { return loaded_; }

private:
  std::atomic<int> loaded_{0};
};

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

TEST(GameSoundsMemoryTest, TheSoundsFitTheDsShareOfMemory) {
  ASSERT_TRUE(ScratchPadd::MemoryStats::linked());
  ScratchPadd::SystemImplementation<HardwareChannelsAudioPadd, Loader> system;
  system.instantiate();
  std::thread mainThread([&] { system.start(); });
  system.waitForStart();
  auto &loader = *std::get<std::unique_ptr<Loader>>(system.getWorkers());
  auto &audio = *std::get<std::unique_ptr<HardwareChannelsAudioPadd>>(system.getWorkers());
  const auto settled = [&] {
    return eventually([&] { return loader.pendingWorkCount() + audio.pendingWorkCount() == 0; });
  };
  ASSERT_TRUE(settled());
  // (the samples sent made first, and kept till after: what's counted is
  // what AudioPadd keeps)
  std::vector<ScratchPadd::Audio::LoadSoundPcm16> loads;
  for (const GameSoundSamples::Rendered &sound : GameSoundSamples::all())
    loads.push_back({.name = std::string(sound.name),
                     .samples = std::make_shared<const std::vector<std::int16_t>>(
                         GameSoundSamples::samples(sound)),
                     .rate = GameSoundSamples::kRate,
                     .channels = 1});
  std::int64_t kept = 0;
  {
    ScratchPadd::MemoryStats::Reader reader;
    for (const auto &load : loads)
      loader.load(load);
    ASSERT_TRUE(eventually([&] { return loader.loaded() == static_cast<int>(loads.size()); }));
    ASSERT_TRUE(settled());
    kept = reader.take().all.inUse;
  }
  system.stop();
  mainThread.join();
  // (on a DS the samples sent are main memory too, while they're loaded:
  // as much again, then let go)
  std::printf("the game's sounds: %zu bytes of samples; AudioPadd keeps %lld bytes for them, of "
              "the DS's %zu\n",
              GameSoundSamples::bytes(), static_cast<long long>(kept), kDsProfile.soundBytes);
  RecordProperty("sound_bytes_kept", std::to_string(kept));
  EXPECT_GE(kept, static_cast<std::int64_t>(GameSoundSamples::bytes())); // (it measured them)
  EXPECT_LE(kept, static_cast<std::int64_t>(kDsProfile.soundBytes));
}
