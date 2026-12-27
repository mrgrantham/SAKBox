#pragma once

// AudioPadd on a Nintendo DS (include AudioPadd.hpp, which picks this there,
// as AudioPadd).
//
// The DS has no floating-point hardware, so the audio engine's mixer, which
// mixes in float, is far too slow there. The DS mixes in hardware instead: 16
// sound channels, each playing samples from memory at its own rate, volume
// and pan. This AudioPadd answers the same messages as the mixing one, and
// plays each sound on a channel:
//
// - Sounds are kept in memory as the hardware plays them: 16-bit or 8-bit
//   mono (stereo is mixed down).
//   - LoadSoundPcm16 (no float work at all) and LoadSoundSamples load samples
//     made in code.
//   - LoadSound loads a WAV file (Wav::read: 8- or 16-bit PCM, or IMA-ADPCM,
//     decoded to 16-bit), typically from the app's file system
//     ("nitro:/sounds/door.wav", once the app has called nitroFSInit()).
// - PlaySound plays a sound on a channel, at its rate times its pitch, with
//   its volume and pan (and its group's, the master volume and mute). With
//   every channel busy, the sound that matters least gives way to it, as
//   the mixing AudioPadd's voices do (Voice.hpp's whichGivesWay: priority,
//   then volume, then age; music files are never taken over); if every
//   sound playing matters more, it isn't played (Playing says so).
// - PlayMusic plays a WAV file the same way, in the music group: loaded whole
//   (there's no streaming), so keep it short, or IMA-ADPCM. It takes over a
//   sound when every channel is busy.
// - LoadSoundImaAdpcm keeps IMA-ADPCM samples where they are (compiled
//   in), which the hardware plays as they are: a quarter of 16-bit's size,
//   and no copy in memory.
// - LoadMadeSound is answered that it can't be: making a sound in float
//   takes a DS seconds.
// - PlayMidi plays a MIDI file (.mid), and PlayMidiSequence a sequence made
//   in code, one at a time: its notes are timed by repeat() (every 10 ms,
//   so a note may be up to 10 ms late) and played on the instrument below.
//   `pitch` is its speed, and `loop` starts it over.
// - PlayMidiEvent plays an event now on the instrument: MadeSounds' note
//   (rendered when the program is built as IMA-ADPCM, MadeSoundsImaAdpcm:
//   15 KB of the program, played from there) at each note's pitch (velocity
//   is volume); notes on MIDI's drum channel (10) play a knock. A note rings
//   out its decay: noteOff doesn't cut it short.
// - SetVoice, StopVoice, StopAll and StopMusic change or stop sounds (and a
//   MIDI file); StopTagged fades out the sounds played with its tag.
// - SoundFonts aren't supported (too big for the DS, and played in float),
//   and are answered with why.
//
// VoiceFinished is sent when a sound's length has played (worked out from its
// rate: the hardware doesn't report it), or a MIDI file's.
//
// What it does with each message is HardwareChannelsPlayer's
// (HardwareChannelsPlayer.hpp), told the time; the padd is its messages,
// its controls and its clock.
//
// The channels are played through SoundChannels (SoundChannels.hpp):
// libnds's on a DS, a recording elsewhere, so the same padd runs on the Mac
// for tests to check what a DS would play (channelsFactory).

#include <AudioPadd/AudioPaddControls.hpp>
#include <AudioPadd/ControlPreview.hpp>
#include <AudioPadd/HardwareChannelsPlayer.hpp>
#include <AudioPadd/SoundChannels.hpp>
#include <ScratchPadd/Audio/Messages.hpp>
#include <ScratchPadd/Base.hpp>

#if defined(__NDS__)
#include <AudioPadd/LibndsChannels.hpp>
using PlatformSoundChannels = ScratchPadd::Audio::LibndsChannels;
#else
#include <AudioPadd/RecordingChannels.hpp>
using PlatformSoundChannels = ScratchPadd::Audio::RecordingChannels;
#endif

#include <chrono>
#include <functional>
#include <memory>
#include <string>

class HardwareChannelsAudioPadd : public ScratchPadd::Base {
public:
  static constexpr int kDrumChannel = ScratchPadd::Audio::HardwareChannelsPlayer::kDrumChannel;

  // What it plays through, made when it's constructed: the platform's
  // (PlatformSoundChannels: libnds's on a DS, a recording elsewhere),
  // unless set otherwise first (a test keeping hold of its recording)
  using ChannelsFactory = std::function<std::unique_ptr<ScratchPadd::Audio::SoundChannels>()>;
  static ChannelsFactory &channelsFactory() {
    static ChannelsFactory factory = [] { return std::make_unique<PlatformSoundChannels>(); };
    return factory;
  }

  HardwareChannelsAudioPadd(ScratchPadd::System *system)
      : Base(system), channels_(channelsFactory()()),
        player_(*channels_,
                [this](ScratchPadd::PaddAddress to, const ScratchPadd::Audio::VoiceFinished &done) {
                  reply(to, done);
                }) {
    using namespace ScratchPadd::Audio;
    const auto answerLoad = [this](ScratchPadd::PaddAddress from, const std::string &name,
                                   const std::string &error) {
      reply(from, SoundLoaded{.name = name, .ok = error.empty(), .error = error});
    };
    receive<LoadSound>([this, answerLoad](const LoadSound &load, ScratchPadd::PaddAddress from) {
      answerLoad(from, load.name, player_.load(load));
    });
    receive<LoadSoundSamples>(
        [this, answerLoad](const LoadSoundSamples &load, ScratchPadd::PaddAddress from) {
          answerLoad(from, load.name, player_.load(load));
        });
    receive<LoadSoundPcm16>(
        [this, answerLoad](const LoadSoundPcm16 &load, ScratchPadd::PaddAddress from) {
          answerLoad(from, load.name, player_.load(load));
        });
    receive<LoadSoundImaAdpcm>(
        [this, answerLoad](const LoadSoundImaAdpcm &load, ScratchPadd::PaddAddress from) {
          answerLoad(from, load.name, player_.load(load));
        });
    receive<LoadMadeSound>([answerLoad](const LoadMadeSound &load, ScratchPadd::PaddAddress from) {
      answerLoad(from, load.name,
                 "sounds aren't made as they load on a DS (float takes seconds): render them "
                 "when the program is built (LoadSoundImaAdpcm)");
    });
    receive<UnloadSound>([this](const UnloadSound &unload) { player_.unload(unload.name); });
    receive<PlaySound>([this](const PlaySound &play, ScratchPadd::PaddAddress from) {
      answerPlay(from, play.name, player_.play(play, from, Clock::now()));
    });
    receive<PlayMusic>([this](const PlayMusic &play, ScratchPadd::PaddAddress from) {
      answerPlay(from, play.path, player_.play(play, from, Clock::now()));
    });
    receive<PlayMidi>([this](const PlayMidi &play, ScratchPadd::PaddAddress from) {
      answerPlay(from, play.path, player_.play(play, from, Clock::now()));
    });
    receive<PlayMidiSequence>([this](const PlayMidiSequence &play, ScratchPadd::PaddAddress from) {
      answerPlay(from, play.name, player_.play(play, from, Clock::now()));
    });
    receive<PlayMidiEvent>(
        [this](const PlayMidiEvent &play) { player_.midi(play.event, Clock::now()); });
    receive<LoadSoundFont>([this](const LoadSoundFont &load, ScratchPadd::PaddAddress from) {
      reply(from, SoundFontLoaded{.path = load.path,
                                  .ok = false,
                                  .error = "SoundFonts aren't supported on the DS"});
    });
    receive<UseBuiltInInstrument>([](const UseBuiltInInstrument &) {}); // the only one
    receive<StopVoice>([this](const StopVoice &stop) { player_.stop(stop.voice); });
    receive<StopTagged>(
        [this](const StopTagged &stop) { player_.stopTagged(stop.tag, Clock::now()); });
    receive<SetVoice>([this](const SetVoice &set) { player_.set(set); });
    receive<StopMusic>([this](const StopMusic &) { player_.stopMusic(); });
    receive<StopAll>([this](const StopAll &) { player_.stopAll(); });
  }

  std::string name() override { return "AudioPadd"; }
  // Ahead of the main thread: mixing late is a gap in the sound
  ScratchPadd::Runs runs() override { return ScratchPadd::Runs::Urgently; }
  ScratchPadd::ControlValueMap generateControls() override { return audioPaddControls(); }
  // The volumes apply to what's playing, and the change is heard at its
  // new level (AudioPadd/ControlPreview.hpp)
  void controlChanged(const std::string &name,
                      const ScratchPadd::ControlTypeVariant &previous) override {
    player_.setLevels(levels());
    const auto preview = AudioPaddPreview::forChange(name, previous, controlValue(name));
    if (preview && control<ScratchPadd::ControlType::Boolean>("previews").value &&
        previewPacer_.start(Clock::now())) {
      player_.preview(preview->keys, preview->volume, preview->group, Clock::now());
    }
  }

  // Plays a MIDI sequence's notes as they come due, and reports voices that
  // have finished, promptly
  std::optional<std::chrono::duration<double>> repeatInterval() override {
    return std::chrono::milliseconds(10);
  }
  void repeat() override { player_.update(Clock::now()); }

  void starting() override {
    player_.setLevels(levels());
    channels_->enable();
  }
  void finishing() override {
    player_.stopAll();
    channels_->disable();
  }

private:
  using Clock = ScratchPadd::Audio::HardwareChannelsPlayer::Clock;

  // The controls' volumes and mute
  ScratchPadd::Audio::HardwareChannelsPlayer::Levels levels() const {
    using ScratchPadd::ControlType::Boolean;
    using ScratchPadd::ControlType::Double;
    return {.master = static_cast<float>(control<Double>("master").value),
            .sounds = static_cast<float>(control<Double>("sounds").value),
            .music = static_cast<float>(control<Double>("music").value),
            .mute = control<Boolean>("mute").value};
  }

  void answerPlay(ScratchPadd::PaddAddress from, const std::string &name,
                  const ScratchPadd::Audio::HardwareChannelsPlayer::Started &started) {
    reply(from, ScratchPadd::Audio::Playing{.name = name,
                                            .voice = started.voice.value_or(0),
                                            .ok = started.voice.has_value(),
                                            .error = started.error});
  }

  std::unique_ptr<ScratchPadd::Audio::SoundChannels> channels_;
  ScratchPadd::Audio::HardwareChannelsPlayer player_;
  AudioPaddPreview::Pacer previewPacer_;
};
