// The DS's AudioPadd's player on its own clock (HardwareChannelsPlayer: the
// time told each call), its channels a recording with that clock
// (RecordingChannels): a sound's voice ends at its length, whoever played it
// told; a sequence made in code plays its notes at their times, looping;
// the music's notes, at a low priority, give way to sounds; the channels
// free themselves as their sounds play out; and the recording mixed down,
// each sound at its time, panned, as loud as it was set
#include <AudioPadd/HardwareChannelsPlayer.hpp>
#include <AudioPadd/RecordingChannels.hpp>
#include <ScratchPadd/Audio/ImaAdpcm.hpp>
#include <ScratchPadd/Audio/MadeSounds.hpp>
#include <ScratchPadd/Audio/MadeSoundsImaAdpcm.hpp>
#include <ScratchPadd/Audio/MidiSequence.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <memory>
#include <vector>

using namespace ScratchPadd::Audio;
using Clock = HardwareChannelsPlayer::Clock;
using Call = RecordingChannels::Call;

namespace {

// A player on a clock of the test's own, and what it told
struct Played {
  Played() {
    channels.setClock([this] { return seconds; });
  }
  Clock::time_point now() const {
    return Clock::time_point{} +
           std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(seconds));
  }
  void at(double s) {
    seconds = s;
    player.update(now());
  }
  std::size_t notes() const {
    std::size_t n = 0;
    for (const Call &call : channels.played())
      n += call.sample.data == MadeSoundsImaAdpcm::note().data() ? 1 : 0;
    return n;
  }

  double seconds = 0;
  RecordingChannels channels;
  std::vector<VoiceFinished> finished;
  HardwareChannelsPlayer player{
      channels,
      [this](ScratchPadd::PaddAddress, const VoiceFinished &done) { finished.push_back(done); }};
};

// A tenth of a second of a steady level, 16-bit at 12000 a second
LoadSoundPcm16 aTenthOf(const std::string &name, std::int16_t level = 16000) {
  return {.name = name,
          .samples = std::make_shared<const std::vector<std::int16_t>>(1200, level),
          .rate = 12000,
          .channels = 1};
}

} // namespace

TEST(HardwareChannelsPlayerTest, AVoiceEndsAtItsLength) {
  Played played;
  ASSERT_EQ(played.player.load(aTenthOf("tap")), "");
  const auto started = played.player.play(PlaySound{.name = "tap"}, {}, played.now());
  ASSERT_TRUE(started.voice);
  played.at(0.09);
  EXPECT_TRUE(played.finished.empty());
  played.at(0.11);
  ASSERT_EQ(played.finished.size(), 1u);
  EXPECT_EQ(played.finished[0].voice, *started.voice);
  EXPECT_EQ(played.player.play(PlaySound{.name = "nothing"}, {}, played.now()).error,
            "no sound named nothing");
}

// A volume, pan or pitch that isn't a number is refused, as the mixing
// AudioPadd refuses it, and a voice told one plays on as it was
TEST(HardwareChannelsPlayerTest, SettingsThatArentNumbersAreRefused) {
  Played played;
  ASSERT_EQ(played.player.load(aTenthOf("tap")), "");
  const auto tap = played.player.play(PlaySound{.name = "tap"}, {}, played.now());
  ASSERT_TRUE(tap.voice);
  const std::size_t before = played.channels.calls().size();
  auto sequence = std::make_shared<MidiSequence>();
  sequence->frames = 1000;
  const VoiceSettings bad{.pitch = std::numeric_limits<float>::quiet_NaN()};
  EXPECT_EQ(played.player.play(PlaySound{.name = "tap", .settings = bad}, {}, played.now()).error,
            kNotPlayable);
  EXPECT_EQ(
      played.player.play(PlayMusic{.path = "any.wav", .settings = bad}, {}, played.now()).error,
      kNotPlayable);
  EXPECT_EQ(played.player
                .play(PlayMidiSequence{.name = "tune", .sequence = sequence, .settings = bad}, {},
                      played.now())
                .error,
            kNotPlayable);
  played.player.set({.voice = *tap.voice, .settings = bad});
  EXPECT_EQ(played.channels.calls().size(), before);
}

// Nor is a level one: each that isn't stays as it was, and the others change
TEST(HardwareChannelsPlayerTest, LevelsThatArentNumbersAreRefused) {
  Played played;
  ASSERT_EQ(played.player.load(aTenthOf("tap")), "");
  constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();
  constexpr float kInfinity = std::numeric_limits<float>::infinity();
  played.player.setLevels({.master = 0.5f, .sounds = 0.5f});
  played.player.setLevels({.master = kNaN, .sounds = kInfinity, .music = kNaN});
  ASSERT_TRUE(played.player.play(PlaySound{.name = "tap"}, {}, played.now()).voice);
  EXPECT_EQ(played.channels.calls().back().sample.volume, 31); // (a quarter of 127)
  played.player.setLevels({.master = 1, .sounds = kNaN});
  EXPECT_EQ(played.channels.calls().back().sample.volume, 63);
}

TEST(HardwareChannelsPlayerTest, ASequencePlaysItsNotesAtTheirTimes) {
  Played played;
  auto sequence = std::make_shared<MidiSequence>();
  sequence->events = {{.frame = 0, .event = MidiEvent::noteOn(0, MadeSounds::kNoteKey, 100)},
                      {.frame = 500, .event = MidiEvent::noteOn(0, MadeSounds::kNoteKey, 100)}};
  sequence->frames = 1000; // (a second, at 1000 a second)
  const auto started = played.player.play(
      PlayMidiSequence{.name = "tune", .sequence = sequence, .settings = {.loop = true}}, {},
      played.now());
  ASSERT_TRUE(started.voice);
  played.at(0.01);
  EXPECT_EQ(played.notes(), 1u);
  played.at(0.49);
  EXPECT_EQ(played.notes(), 1u);
  played.at(0.51);
  EXPECT_EQ(played.notes(), 2u);
  played.at(1.01); // (round again)
  EXPECT_EQ(played.notes(), 3u);
  played.player.stopMusic(); // (the sequence told, and its notes stopped)
  EXPECT_EQ(std::count_if(played.finished.begin(), played.finished.end(),
                          [](const VoiceFinished &done) { return done.name == "tune"; }),
            1);
}

// Sounds played with a tag stop together: each fades out over a few updates
// (killed at once, a channel clicks), and whoever played it is told once;
// one of another tag, or none, and the instrument's notes play on
TEST(HardwareChannelsPlayerTest, TheSoundsOfATagFadeOutTogether) {
  Played played;
  LoadSoundPcm16 second = aTenthOf("ring");
  second.samples = std::make_shared<const std::vector<std::int16_t>>(12000, std::int16_t{16000});
  ASSERT_EQ(played.player.load(second), "");
  const auto ring = [&](std::uint32_t tag) {
    const auto started = played.player.play(
        PlaySound{.name = "ring", .settings = {.volume = 0.5f}, .tag = tag}, {}, played.now());
    EXPECT_TRUE(started.voice);
    return started.voice.value_or(0);
  };
  const std::vector<VoiceId> tagged{ring(7), ring(7)};
  ring(8);
  ring(0);
  played.player.midi(MidiEvent::noteOn(0, 60, 100), played.now());
  played.at(0.1);
  played.player.stopTagged(7, played.now());
  played.player.stopTagged(0, played.now()); // (no tag: nothing's)
  for (int i = 1; i <= 10; ++i)
    played.at(0.1 + 0.01 * i);
  std::vector<int> softer; // (the first one's channel, as it's turned down)
  std::vector<int> killed;
  double killedAt = 0;
  for (const Call &call : played.channels.calls()) {
    if (call.kind == Call::Kind::Set) {
      EXPECT_LT(call.channel, 2);
      if (call.channel == 0)
        softer.push_back(call.sample.volume);
    }
    if (call.kind == Call::Kind::Kill) {
      killed.push_back(call.channel);
      killedAt = call.at;
    }
  }
  ASSERT_GE(softer.size(), 4u);
  EXPECT_LT(softer.front(), 63); // (it began at half of 127)
  EXPECT_TRUE(std::is_sorted(softer.rbegin(), softer.rend()));
  EXPECT_LE(softer.back(), 16); // (nearly silent when it's killed)
  EXPECT_EQ(killed, (std::vector<int>{0, 1}));
  EXPECT_NEAR(killedAt, 0.1 + HardwareChannelsPlayer::kFadeSeconds, 0.011);
  std::vector<VoiceId> told(played.finished.size());
  std::transform(played.finished.begin(), played.finished.end(), told.begin(),
                 [](const VoiceFinished &done) { return done.voice; });
  EXPECT_EQ(told, tagged);
}

// Every channel ringing with the music's notes at a low priority: a sound
// takes one; with sounds that matter more on all, a note isn't played
TEST(HardwareChannelsPlayerTest, TheMusicsNotesGiveWayToSounds) {
  Played played;
  for (int i = 0; i < SoundChannels::kChannels; ++i)
    played.player.midi(MidiEvent::noteOn(0, 60 + i, 100), played.now(), {.priority = 40});
  EXPECT_EQ(played.channels.played().size(), 16u);
  ASSERT_EQ(played.player.load(aTenthOf("ping")), "");
  for (int i = 0; i < SoundChannels::kChannels; ++i)
    EXPECT_TRUE(
        played.player
            .play(PlaySound{.name = "ping", .settings = {.priority = 200}}, {}, played.now())
            .voice);
  played.player.midi(MidiEvent::noteOn(0, 72, 100), played.now(), {.priority = 40});
  EXPECT_EQ(played.notes(), 16u); // (refused: every channel's sound matters more)
}

// With a clock, a channel is free again once its sound has played out
TEST(HardwareChannelsPlayerTest, TheRecordingsChannelsPlayOut) {
  Played played;
  const std::vector<std::int16_t> silence(1200);
  const SoundChannels::Sample tenth{.data = silence.data(), .bytes = 2400, .rate = 12000};
  for (int i = 0; i < SoundChannels::kChannels; ++i)
    EXPECT_EQ(played.channels.play(tenth), i);
  EXPECT_EQ(played.channels.play(tenth), -1);
  played.seconds = 0.11;
  EXPECT_EQ(played.channels.play(tenth), 0);
}

// Mixed down: a sound from its time to its end, its volume and pan as the
// hardware has them; IMA-ADPCM decoded as the DS decodes it
TEST(HardwareChannelsPlayerTest, TheRecordingMixedDown) {
  Played played;
  played.seconds = 0.5;
  const std::vector<std::int16_t> level(1200, 16000);
  const std::vector<std::uint8_t> packed = ImaAdpcm::forDs(level);
  played.channels.play({.data = level.data(),
                        .bytes = level.size() * 2,
                        .rate = 12000,
                        .volume = 127,
                        .pan = 0}); // (all the way left)
  played.channels.play({.data = packed.data(),
                        .bytes = packed.size(),
                        .format = SoundChannels::Format::ImaAdpcm,
                        .rate = 12000,
                        .volume = 127,
                        .pan = 127}); // (all the way right)
  const std::uint32_t rate = 8000;
  const std::vector<std::int16_t> mix = played.channels.mixDown(rate, 1);
  ASSERT_EQ(mix.size(), 2u * rate);
  const auto frame = [&](double at) { return 2 * static_cast<std::size_t>(at * rate); };
  EXPECT_EQ(mix[frame(0.4)], 0);
  EXPECT_EQ(mix[frame(0.4) + 1], 0);
  EXPECT_NEAR(mix[frame(0.55)], 16000, 40);
  EXPECT_EQ(mix[frame(0.55) + 1] > 15000, true); // (decoded close: IMA-ADPCM)
  EXPECT_EQ(mix[frame(0.7)], 0);                 // (played out)
}
