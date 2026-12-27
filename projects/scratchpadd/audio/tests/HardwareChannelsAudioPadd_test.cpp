// The DS's AudioPadd on the Mac, its hardware channels a recording
// (RecordingChannels): what it would play on a DS, on which channel, at what
// rate, volume and pan; which sound gives way when all sixteen are busy (the
// same rule as the mixing AudioPadd's voices: Voice.hpp's whichGivesWay);
// music never taken over; IMA-ADPCM played from where it is, the
// instrument's too.
#include <AudioPadd/HardwareChannelsAudioPadd.hpp>
#include <ScratchPadd/Audio/ImaAdpcm.hpp>
#include <ScratchPadd/Audio/MadeSounds.hpp>
#include <ScratchPadd/Audio/MadeSoundsImaAdpcm.hpp>
#include <ScratchPadd/ScratchPadd.hpp>
#include <ScratchPadd/Testing.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

using namespace std::chrono_literals;
using namespace ScratchPadd::Audio;
using Access = ScratchPadd::PaddTestAccess;
using Call = RecordingChannels::Call;

namespace {

// Asks the padd for things and keeps its answers
class Asker : public ScratchPadd::Base {
public:
  Asker(ScratchPadd::System *system) : Base(system) {
    receive<Playing>([this](const Playing &playing) {
      std::lock_guard lock(mutex_);
      playing_.push_back(playing);
    });
    receive<SoundLoaded>([this](const SoundLoaded &loaded) {
      std::lock_guard lock(mutex_);
      loaded_.push_back(loaded);
    });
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
  std::vector<SoundLoaded> loaded() {
    std::lock_guard lock(mutex_);
    return loaded_;
  }

private:
  std::mutex mutex_;
  std::vector<Playing> playing_;
  std::vector<SoundLoaded> loaded_;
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

// The padd running, playing into a recording the test keeps
struct Running {
  ScratchPadd::SystemImplementation<HardwareChannelsAudioPadd, Asker> system;
  RecordingChannels *channels = nullptr;
  std::thread mainThread;

  Running() {
    HardwareChannelsAudioPadd::channelsFactory() = [this] {
      auto recording = std::make_unique<RecordingChannels>();
      channels = recording.get();
      return recording;
    };
    system.instantiate();
    mainThread = std::thread([this] { system.start(); });
    system.waitForStart();
  }
  ~Running() {
    system.stop();
    mainThread.join();
    HardwareChannelsAudioPadd::channelsFactory() = [] {
      return std::make_unique<RecordingChannels>();
    };
  }
  Asker &asker() { return *std::get<std::unique_ptr<Asker>>(system.workers()); }
  HardwareChannelsAudioPadd &padd() {
    return *std::get<std::unique_ptr<HardwareChannelsAudioPadd>>(system.workers());
  }
  bool settles() {
    return eventually([&] { return padd().pendingWorkCount() + asker().pendingWorkCount() == 0; });
  }
  // The padd's answers to the last `count` plays
  std::vector<Playing> lastAnswers(std::size_t count) {
    EXPECT_TRUE(eventually([&] { return asker().playing().size() >= count; }));
    const std::vector<Playing> all = asker().playing();
    return {all.end() - static_cast<std::ptrdiff_t>(count), all.end()};
  }
};

// A second of 16-bit samples at `rate`, loaded as `name`
LoadSoundPcm16 aSecondOf(const std::string &name, std::uint32_t rate = 12000) {
  return {.name = name,
          .samples = std::make_shared<const std::vector<std::int16_t>>(rate, std::int16_t{1000}),
          .rate = rate,
          .channels = 1};
}

} // namespace

// A sound plays on a channel at its rate times its pitch, its volume and pan
// as the hardware has them, its samples written out of the cache as loaded
TEST(HardwareChannelsAudioPaddTest, PlaysOnAChannel) {
  Running running;
  running.asker().ask(aSecondOf("tap"));
  running.asker().ask(
      PlaySound{.name = "tap", .settings = {.volume = 0.5f, .pan = -1, .pitch = 2}});
  ASSERT_TRUE(running.settles());
  ASSERT_EQ(running.lastAnswers(1)[0].ok, true);
  const std::vector<Call> played = running.channels->played();
  ASSERT_EQ(played.size(), 1u);
  EXPECT_EQ(played[0].sample.rate, 24000);
  EXPECT_EQ(played[0].sample.format, SoundChannels::Format::Pcm16);
  EXPECT_EQ(played[0].sample.bytes, 12000u * 2);
  EXPECT_EQ(played[0].sample.pan, 1);     // (all the way left)
  EXPECT_EQ(played[0].sample.volume, 63); // (half of 127)
  const std::vector<Call> calls = running.channels->calls();
  EXPECT_TRUE(std::any_of(calls.begin(), calls.end(), [](const Call &call) {
    return call.kind == Call::Kind::Flush && call.bytes == 12000u * 2;
  }));
}

// All sixteen channels busy: a sound that matters more takes over the one
// that matters least (its channel killed and given again); one that
// matters less than all of them isn't played, and is told why
TEST(HardwareChannelsAudioPaddTest, TheLeastGivesWayWhenEveryChannelIsBusy) {
  Running running;
  running.asker().ask(aSecondOf("hum"));
  for (int i = 0; i < SoundChannels::kChannels; ++i)
    running.asker().ask(PlaySound{
        .name = "hum",
        .settings = {.loop = true, .priority = static_cast<std::uint8_t>(i == 5 ? 20 : 100)}});
  running.asker().ask(PlaySound{.name = "hum", .settings = {.priority = 10}});
  running.asker().ask(PlaySound{.name = "hum", .settings = {.priority = kTopPriority}});
  ASSERT_TRUE(running.settles());
  const std::vector<Playing> answers = running.lastAnswers(2);
  EXPECT_FALSE(answers[0].ok);
  EXPECT_NE(answers[0].error.find("in use"), std::string::npos) << answers[0].error;
  EXPECT_TRUE(answers[1].ok) << answers[1].error;
  const std::vector<Call> calls = running.channels->calls();
  std::vector<Call> kills;
  std::copy_if(calls.begin(), calls.end(), std::back_inserter(kills),
               [](const Call &call) { return call.kind == Call::Kind::Kill; });
  ASSERT_EQ(kills.size(), 1u);
  EXPECT_EQ(kills[0].channel, 5); // (the low one's)
  EXPECT_EQ(running.channels->played().back().channel, 5);
}

// The sounds played with a tag stop together (HardwareChannelsPlayer_test:
// how they fade)
TEST(HardwareChannelsAudioPaddTest, TheSoundsOfATagStopTogether) {
  Running running;
  running.asker().ask(aSecondOf("hum"));
  for (const std::uint32_t tag : {7u, 8u, 7u})
    running.asker().ask(PlaySound{.name = "hum", .settings = {.loop = true}, .tag = tag});
  running.asker().ask(StopTagged{.tag = 7});
  ASSERT_TRUE(running.settles());
  EXPECT_TRUE(eventually([&] { return !running.channels->busy(0) && !running.channels->busy(2); }));
  EXPECT_TRUE(running.channels->busy(1));
}

// A music file is never taken over; it takes over a sound itself
TEST(HardwareChannelsAudioPaddTest, MusicIsNeverTakenOver) {
  Running running;
  running.asker().ask(aSecondOf("hum"));
  // (fifteen sounds, then a music file as the sixteenth: a WAV written here)
  for (int i = 0; i + 1 < SoundChannels::kChannels; ++i)
    running.asker().ask(PlaySound{.name = "hum", .settings = {.loop = true}});
  const std::vector<std::int16_t> tune(12000, 2000);
  const std::vector<std::uint8_t> wav = Wav::write16(tune, 12000, 1);
  const auto written = [&](const std::string &name) {
    const std::string path = testing::TempDir() + name;
    std::ofstream(path, std::ios::binary)
        .write(reinterpret_cast<const char *>(wav.data()),
               static_cast<std::streamsize>(wav.size()));
    return path;
  };
  running.asker().ask(PlayMusic{.path = written("tune.wav"), .settings = {.loop = true}});
  ASSERT_TRUE(running.settles());
  ASSERT_TRUE(running.lastAnswers(1)[0].ok) << running.lastAnswers(1)[0].error;
  const int musicChannel = running.channels->played().back().channel;
  running.asker().ask(PlaySound{.name = "hum", .settings = {.priority = kTopPriority}});
  running.asker().ask(PlayMusic{.path = written("another.wav")});
  ASSERT_TRUE(running.settles());
  const std::vector<Playing> answers = running.lastAnswers(2);
  EXPECT_TRUE(answers[0].ok);
  EXPECT_TRUE(answers[1].ok) << answers[1].error; // (a sound gave way to it)
  EXPECT_TRUE(running.channels->busy(musicChannel));
  for (const Call &call : running.channels->calls())
    EXPECT_FALSE(call.kind == Call::Kind::Kill && call.channel == musicChannel);
}

// IMA-ADPCM (compiled in) is played from where it is, never copied: the
// hardware reads it there
TEST(HardwareChannelsAudioPaddTest, ImaAdpcmPlaysFromWhereItIs) {
  Running running;
  static const std::vector<std::uint8_t> kPacked =
      ImaAdpcm::forDs(std::vector<std::int16_t>(1201, std::int16_t{1000}));
  running.asker().ask(LoadSoundImaAdpcm{.name = "ping", .bytes = kPacked, .rate = 12000});
  running.asker().ask(PlaySound{.name = "ping"});
  ASSERT_TRUE(running.settles());
  ASSERT_TRUE(running.lastAnswers(1)[0].ok);
  const std::vector<Call> played = running.channels->played();
  ASSERT_EQ(played.size(), 1u);
  EXPECT_EQ(played[0].sample.format, SoundChannels::Format::ImaAdpcm);
  EXPECT_EQ(played[0].sample.data, kPacked.data());
  EXPECT_EQ(played[0].sample.bytes, kPacked.size());
}

// A sound to make as it loads is answered that it can't be: float takes a
// DS seconds (its sounds are rendered when it's built)
TEST(HardwareChannelsAudioPaddTest, SoundsArentMadeAsTheyLoad) {
  Running running;
  running.asker().ask(LoadMadeSound{.name = "tap"});
  ASSERT_TRUE(running.settles());
  const std::vector<SoundLoaded> loaded = running.asker().loaded();
  ASSERT_EQ(loaded.size(), 1u);
  EXPECT_FALSE(loaded[0].ok);
}

// The instrument's note is IMA-ADPCM in the program, played from there at
// each note's pitch
TEST(HardwareChannelsAudioPaddTest, TheInstrumentPlaysFromTheProgram) {
  Running running;
  running.asker().ask(PlayMidiEvent{.event = MidiEvent::noteOn(0, MadeSounds::kNoteKey + 12, 100)});
  ASSERT_TRUE(running.settles());
  const std::vector<Call> played = running.channels->played();
  ASSERT_EQ(played.size(), 1u);
  EXPECT_EQ(played[0].sample.format, SoundChannels::Format::ImaAdpcm);
  EXPECT_EQ(played[0].sample.data, MadeSoundsImaAdpcm::note().data());
  EXPECT_EQ(played[0].sample.rate, 2 * MadeSoundsImaAdpcm::kRate); // (an octave up)
}
