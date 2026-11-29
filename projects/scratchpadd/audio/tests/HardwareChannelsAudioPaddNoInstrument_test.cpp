// The DS's AudioPadd built without the instrument
// (SCRATCHPADD_AUDIO_NO_INSTRUMENT: its note and knock left out of the
// program): a MIDI file is answered with why, a MIDI event plays nothing,
// and sounds play as ever
#include <AudioPadd/HardwareChannelsAudioPadd.hpp>
#include <ScratchPadd/ScratchPadd.hpp>
#include <ScratchPadd/Testing.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

using namespace std::chrono_literals;
using namespace ScratchPadd::Audio;
using Access = ScratchPadd::PaddTestAccess;

namespace {

class Asker : public ScratchPadd::Base {
public:
  Asker(ScratchPadd::System *system) : Base(system) {
    receive<Playing>([this](const Playing &playing) {
      std::lock_guard lock(mutex_);
      playing_.push_back(playing);
    });
    receive<SoundLoaded>([](const SoundLoaded &) {});
    receive<VoiceFinished>([](const VoiceFinished &) {});
  }
  std::string name() override { return "Asker"; }
  ScratchPadd::ControlValueMap generateControls() override { return {}; }
  template <typename T> void ask(T contents) {
    ASSERT_TRUE(Access::sendTo(*this, Access::addressOf<HardwareChannelsAudioPadd>(*this),
                               std::move(contents)));
  }
  std::vector<Playing> playing() {
    std::lock_guard lock(mutex_);
    return playing_;
  }

private:
  std::mutex mutex_;
  std::vector<Playing> playing_;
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

TEST(HardwareChannelsAudioPaddNoInstrumentTest, NoMidiButSoundsPlay) {
  RecordingChannels *channels = nullptr;
  HardwareChannelsAudioPadd::channelsFactory() = [&] {
    auto recording = std::make_unique<RecordingChannels>();
    channels = recording.get();
    return recording;
  };
  ScratchPadd::SystemImplementation<HardwareChannelsAudioPadd, Asker> system;
  system.instantiate();
  std::thread mainThread([&] { system.start(); });
  system.waitForStart();
  auto &asker = *std::get<std::unique_ptr<Asker>>(system.getWorkers());
  asker.ask(PlayMidiEvent{.event = MidiEvent::noteOn(0, 72, 100)});
  asker.ask(PlayMidi{.path = "tune.mid"});
  asker.ask(LoadSoundPcm16{.name = "tap",
                           .samples = std::make_shared<const std::vector<std::int16_t>>(100),
                           .rate = 12000,
                           .channels = 1});
  asker.ask(PlaySound{.name = "tap"});
  ASSERT_TRUE(eventually([&] { return asker.playing().size() == 2; }));
  const std::vector<Playing> answers = asker.playing();
  EXPECT_FALSE(answers[0].ok);
  EXPECT_NE(answers[0].error.find("no instrument"), std::string::npos) << answers[0].error;
  EXPECT_TRUE(answers[1].ok) << answers[1].error;
  ASSERT_NE(channels, nullptr);
  EXPECT_EQ(channels->played().size(), 1u); // (the tap: the note played nothing)
  system.stop();
  mainThread.join();
  HardwareChannelsAudioPadd::channelsFactory() = [] {
    return std::make_unique<RecordingChannels>();
  };
}
