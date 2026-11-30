// The game's sounds in the DS's AudioPadd (HardwareChannelsAudioPadd, its
// channels a recording on the Mac), loaded as the app loads them
// (ScreenPadd::prepare: LoadSoundImaAdpcm each, played from the program)
// and the instrument's note played (the music's), the main memory it keeps
// for them measured by the counting allocator and, with the samples
// compiled in, held to the DS's share for sound
// (PlatformProfile::soundBytes).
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
  std::vector<ScratchPadd::Audio::LoadSoundImaAdpcm> loads;
  for (const GameSoundSamples::Rendered &sound : GameSoundSamples::all())
    loads.push_back(
        {.name = std::string(sound.name), .bytes = sound.bytes, .rate = GameSoundSamples::kRate});
  std::int64_t kept = 0;
  {
    ScratchPadd::MemoryStats::Reader reader;
    for (const auto &load : loads)
      loader.send(load);
    ASSERT_TRUE(eventually([&] { return loader.loaded() == static_cast<int>(loads.size()); }));
    loader.send(
        ScratchPadd::Audio::PlayMidiEvent{ScratchPadd::Audio::MidiEvent::noteOn(0, 60, 100)});
    ASSERT_TRUE(settled());
    kept = reader.take().all.inUse;
  }
  system.stop();
  mainThread.join();
  // (the samples are in the program, compiled in, and played from there:
  // AudioPadd keeps only their names and voices)
  const std::size_t samples = GameSoundSamples::bytes() + instrumentBytes();
  std::printf("the game's sounds: %zu bytes of samples, the instrument's %zu, compiled in; "
              "AudioPadd keeps %lld bytes for them; in all %lld of the DS's %zu\n",
              GameSoundSamples::bytes(), instrumentBytes(), static_cast<long long>(kept),
              static_cast<long long>(kept + static_cast<std::int64_t>(samples)),
              kDsProfile.soundBytes);
  RecordProperty("sound_bytes_kept", std::to_string(kept));
  EXPECT_LT(kept, static_cast<std::int64_t>(GameSoundSamples::bytes())); // (no copies)
  EXPECT_LE(kept + static_cast<std::int64_t>(samples),
            static_cast<std::int64_t>(kDsProfile.soundBytes));
}
