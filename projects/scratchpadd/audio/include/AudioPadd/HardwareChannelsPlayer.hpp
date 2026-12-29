#pragma once

// What the DS's AudioPadd (HardwareChannelsAudioPadd.hpp) does with its
// messages, without the padd: each sound on one of the hardware's channels
// (SoundChannels), the sound that matters least giving way when every one
// is busy, MIDI on the instrument, and each voice's end worked out from its
// length (the hardware doesn't report it). Every call is told the time, so
// the padd plays it on the real clock, and a run on the Mac on its own
// (scripted_play --listen: a game's sounds as a DS would play them, its
// channels a recording, mixed down).
//
//   HardwareChannelsPlayer player(channels, [&](PaddAddress to, const VoiceFinished &f) {...});
//   player.load(LoadSoundImaAdpcm{...});
//   player.play(PlaySound{...}, from, now);
//   player.update(now); // (often: MIDI's notes as they come due, voices ended)

#include <AudioPadd/SoundChannels.hpp>
#include <ScratchPadd/Audio/ImaAdpcm.hpp>
#include <ScratchPadd/Audio/MadeSounds.hpp>
#include <ScratchPadd/Audio/MadeSoundsImaAdpcm.hpp>
#include <ScratchPadd/Audio/Messages.hpp>
#include <ScratchPadd/Audio/MidiSequence.hpp>
#include <ScratchPadd/Audio/WavReader.hpp>
#include <ScratchPadd/Base.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace ScratchPadd::Audio {

class HardwareChannelsPlayer {
public:
  static constexpr int kDrumChannel = 9; // MIDI's channel 10
  // How long sounds stopped by their tag take to fade out, a step at each
  // update: long enough that a channel doesn't click, too short to notice
  static constexpr double kFadeSeconds = 0.06;
  using Clock = std::chrono::steady_clock;
  // Tells whoever played a voice that it's done
  using Finished = std::function<void(PaddAddress to, const VoiceFinished &finished)>;
  // The group volumes, the master volume and mute (the padd's controls)
  struct Levels {
    float master = 1, sounds = 1, music = 1;
    bool mute = false;
  };
  // A play's answer: its voice, or why not
  struct Started {
    std::optional<VoiceId> voice;
    std::string error;
  };

  HardwareChannelsPlayer(SoundChannels &channels, Finished finished)
      : channels_(channels), finished_(std::move(finished)) {
    // (the instrument's samples written out of the CPU's cache: the
    // hardware reads main memory directly)
    channels_.flush(instrument_.note.data(), instrument_.note.bytes());
    channels_.flush(instrument_.knock.data(), instrument_.knock.bytes());
  }

  // The levels from now on, applied to what's playing. A volume that isn't a
  // number is refused, as in playable(): that one stays as it was
  void setLevels(const Levels &levels) {
    const auto take = [](float &level, float given) {
      if (std::isfinite(given)) {
        level = given;
      }
    };
    take(levels_.master, levels.master);
    take(levels_.sounds, levels.sounds);
    take(levels_.music, levels.music);
    levels_.mute = levels.mute;
    for (auto &[id, voice] : voices_) {
      apply(voice);
    }
  }

  // Loading: each answers why not ("": loaded)
  std::string load(const LoadSound &load) {
    std::string error;
    if (std::optional<Sound> sound = loadWav(load.path, error)) {
      keep(load.name, std::move(*sound));
    }
    return error;
  }
  std::string load(const LoadSoundSamples &load) { return keepMono(load); }
  std::string load(const LoadSoundPcm16 &load) { return keepMono(load); }
  std::string load(const LoadSoundImaAdpcm &load) {
    if (load.bytes.size() <= ImaAdpcm::kDsHeaderBytes) {
      return "no samples";
    }
    keep(load.name, Sound{.imaAdpcm = load.bytes, .rate = load.rate});
    return "";
  }
  void unload(const std::string &name) { forget(name); }

  Started play(const PlaySound &play, PaddAddress from, Clock::time_point now) {
    auto sound = sounds_.find(play.name);
    if (sound == sounds_.end()) {
      return {.error = "no sound named " + play.name};
    }
    if (!playable(play.settings)) {
      return {.error = kNotPlayable};
    }
    const std::optional<VoiceId> voice =
        start(sound->second, play.name, play.settings, Group::Sounds, from, now, play.tag);
    return {voice, voice ? "" : "every sound channel is in use by sounds that matter more"};
  }
  // A music file: loaded whole (there's no streaming), so short, or IMA-ADPCM
  Started play(const PlayMusic &play, PaddAddress from, Clock::time_point now) {
    if (!playable(play.settings)) {
      return {.error = kNotPlayable};
    }
    std::string error;
    std::optional<Sound> sound = loadWav(play.path, error);
    if (!sound) {
      return {.error = error};
    }
    // Kept while it plays, under its path (a voice points at its sound)
    const Sound &kept = keep(kMusicPrefix + play.path, std::move(*sound));
    const std::optional<VoiceId> voice =
        start(kept, kMusicPrefix + play.path, play.settings, Group::Music, from, now);
    return {voice, voice ? "" : "every sound channel is in use"};
  }
  Started play(const PlayMidi &play, PaddAddress from, Clock::time_point now) {
    std::string error;
    std::shared_ptr<const MidiSequence> midi;
    if (std::optional<std::vector<std::uint8_t>> bytes = readFile(play.path, error)) {
      midi = readMidi(bytes->data(), bytes->size(), kMidiTicksPerSecond, error);
    }
    if (!midi) {
      return {.error = error};
    }
    return startSequence(midi, kMidiTicksPerSecond, play.path, play.settings, from, now);
  }
  Started play(const PlayMidiSequence &play, PaddAddress from, Clock::time_point now) {
    if (!play.sequence || play.rate == 0) {
      return {.error = "no sequence"};
    }
    return startSequence(play.sequence, play.rate, play.name, play.settings, from, now);
  }

  // A MIDI event now on the instrument, at `played`'s volume, pan and
  // priority (a sequence's, or as made for an event): MadeSounds' note at
  // each note's pitch (velocity is volume), a knock on MIDI's drum channel.
  // A note rings out its decay: noteOff doesn't cut it short.
  void midi(const MidiEvent &event, Clock::time_point now, const VoiceSettings &played = {}) {
    if (event.kind() != MidiEvent::NoteOn || event.data2 == 0) {
      return; // (noteOff: the note rings out its decay)
    }
    const bool drum = event.channel() == kDrumChannel;
    const float pitch = drum ? 1.0f : pitchOf(event.data1);
    start(drum ? instrument_.knock : instrument_.note, drum ? "drum" : "note",
          {.volume = played.volume * static_cast<float>(event.data2) / 127.0f,
           .pan = played.pan,
           .pitch = pitch,
           .priority = played.priority},
          Group::Music, PaddAddress(), now);
  }
  // The instrument's note at each of `keys` (a volume control's preview)
  void preview(std::span<const int> keys, float volume, Group group, Clock::time_point now) {
    for (const int key : keys) {
      start(instrument_.note, "preview", {.volume = volume, .pitch = pitchOf(key)}, group,
            PaddAddress(), now);
    }
  }

  void stop(VoiceId id) {
    if (sequence_ && sequence_->voice == id) {
      stopSequence();
    } else {
      stopVoice(id);
    }
  }
  // Every sound played with `tag` (0: none) fades out over the next updates
  void stopTagged(std::uint32_t tag, Clock::time_point now) {
    for (auto &[id, voice] : voices_) {
      if (tag != 0 && voice.tag == tag && !voice.fadingSince) {
        voice.fadingSince = now;
      }
    }
  }
  void set(const SetVoice &set) {
    auto voice = voices_.find(set.voice);
    if (voice != voices_.end() && playable(set.settings)) {
      voice->second.settings = set.settings;
      apply(voice->second);
    }
  }
  void stopMusic() {
    stopSequence();
    stopGroup(Group::Music);
  }
  void stopAll() {
    stopMusic();
    stopGroup(Group::Sounds);
  }

  // Plays the MIDI that's come due, turns down the voices fading out, and
  // reports those that have ended
  void update(Clock::time_point now) {
    advanceSequence(now);
    fade(now);
    std::vector<std::pair<VoiceId, Voice>> done;
    std::erase_if(voices_, [&](auto &entry) {
      if (!entry.second.ends || now < *entry.second.ends) {
        return false;
      }
      done.emplace_back(entry.first, entry.second);
      return true;
    });
    for (const auto &[id, voice] : done) {
      finished(voice, id);
    }
  }

private:
  // MIDI files are read with times in milliseconds
  static constexpr std::uint32_t kMidiTicksPerSecond = 1000;
  // A music file is kept among the sounds under its path, after this
  static constexpr const char *kMusicPrefix = "music:";
  // A music file asking for a channel: it takes over any sound
  static constexpr Contender kMusicContender{.priority = kTopPriority,
                                             .volume = std::numeric_limits<float>::infinity()};

  // A sound as the hardware plays it: 16-bit or 8-bit mono, kept here, or
  // IMA-ADPCM from where it is (compiled in), at `rate`
  struct Sound {
    std::vector<std::int16_t> samples16;
    std::vector<std::int8_t> samples8;      // (8-bit sounds only)
    std::span<const std::uint8_t> imaAdpcm; // (IMA-ADPCM sounds only: not a copy)
    std::uint32_t rate = 0;

    SoundChannels::Format format() const {
      if (!imaAdpcm.empty()) {
        return SoundChannels::Format::ImaAdpcm;
      }
      return samples8.empty() ? SoundChannels::Format::Pcm16 : SoundChannels::Format::Pcm8;
    }
    const void *data() const {
      switch (format()) {
      case SoundChannels::Format::Pcm8:
        return samples8.data();
      case SoundChannels::Format::ImaAdpcm:
        return imaAdpcm.data();
      case SoundChannels::Format::Pcm16:
        break;
      }
      return samples16.data();
    }
    std::size_t bytes() const {
      switch (format()) {
      case SoundChannels::Format::Pcm8:
        return samples8.size();
      case SoundChannels::Format::ImaAdpcm:
        return imaAdpcm.size();
      case SoundChannels::Format::Pcm16:
        break;
      }
      return samples16.size() * sizeof(std::int16_t);
    }
    std::size_t frames() const {
      switch (format()) {
      case SoundChannels::Format::Pcm8:
        return samples8.size();
      case SoundChannels::Format::ImaAdpcm:
        return ImaAdpcm::dsFrames(imaAdpcm.size());
      case SoundChannels::Format::Pcm16:
        break;
      }
      return samples16.size();
    }
  };
  struct Voice {
    int channel = -1;
    std::string sound;
    const Sound *data = nullptr;
    VoiceSettings settings;
    Group group = Group::Sounds;
    PaddAddress from;
    std::uint32_t tag = 0;
    std::optional<Clock::time_point> ends;        // none while it loops
    std::optional<Clock::time_point> fadingSince; // (stopped by its tag)
    float faded = 1;                              // ...and how loud that leaves it, 1 to 0
    // A music file's: never taken over (the instrument's notes can be)
    bool music() const { return sound.starts_with(kMusicPrefix); }
  };
  // The instrument's sounds (MIDI's notes and drums, the volume previews):
  // IMA-ADPCM, compiled in, played from there
  struct Instrument {
    Sound note{.imaAdpcm = MadeSoundsImaAdpcm::note(), .rate = MadeSoundsImaAdpcm::kRate};
    Sound knock{.imaAdpcm = MadeSoundsImaAdpcm::knock(), .rate = MadeSoundsImaAdpcm::kRate};
  };
  // The MIDI sequence playing
  struct Sequence {
    std::shared_ptr<const MidiSequence> midi;
    std::uint32_t rate = kMidiTicksPerSecond; // (its frames a second)
    std::string name;
    VoiceSettings settings;
    PaddAddress from;
    VoiceId voice = 0; // for Playing and VoiceFinished
    Clock::time_point started;
    std::size_t next = 0; // the next event to play
  };

  static float pitchOf(int key) {
    return std::pow(2.0f, static_cast<float>(key - MadeSounds::kNoteKey) / 12.0f);
  }

  // `interleaved` (float, 16-bit or 8-bit) as a sound the hardware can play:
  // mono, stereo mixed down; 8-bit stays 8-bit, the rest is 16-bit
  template <typename Sample>
  static Sound mono(const std::vector<Sample> &interleaved, std::uint32_t rate,
                    std::uint32_t channels) {
    Sound sound{.rate = rate};
    const std::size_t frames = interleaved.size() / channels;
    if constexpr (std::is_floating_point_v<Sample>) {
      sound.samples16.resize(frames);
      for (std::size_t f = 0; f < frames; ++f) {
        float mixed = 0;
        for (std::uint32_t c = 0; c < channels; ++c) {
          mixed += interleaved[f * channels + c];
        }
        sound.samples16[f] = static_cast<std::int16_t>(
            std::clamp(mixed / static_cast<float>(channels), -1.0f, 1.0f) * 32767);
      }
    } else {
      // Integer samples are averaged in integers: no float
      std::vector<Sample> &out = [&]() -> std::vector<Sample> & {
        if constexpr (std::is_same_v<Sample, std::int8_t>) {
          return sound.samples8;
        } else {
          return sound.samples16;
        }
      }();
      out.resize(frames);
      for (std::size_t f = 0; f < frames; ++f) {
        int mixed = 0;
        for (std::uint32_t c = 0; c < channels; ++c) {
          mixed += interleaved[f * channels + c];
        }
        out[f] = static_cast<Sample>(mixed / static_cast<int>(channels));
      }
    }
    return sound;
  }
  // Samples made in code (float or 16-bit), kept as the hardware plays them
  template <typename Load> std::string keepMono(const Load &load) {
    if (!load.samples || load.channels == 0) {
      return "no samples";
    }
    keep(load.name, mono(*load.samples, load.rate, load.channels));
    return "";
  }

  static std::optional<std::vector<std::uint8_t>> readFile(const std::string &path,
                                                           std::string &error) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
      error = "can't open " + path;
      return std::nullopt;
    }
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(file), {});
  }

  static std::optional<Sound> loadWav(const std::string &path, std::string &error) {
    std::optional<std::vector<std::uint8_t>> bytes = readFile(path, error);
    if (!bytes) {
      return std::nullopt;
    }
    Wav::Sound wav;
    if (!Wav::read(bytes->data(), bytes->size(), wav, error)) {
      error = path + ": " + error;
      return std::nullopt;
    }
    return wav.bits == 8 ? mono(wav.samples8, wav.rate, wav.channels)
                         : mono(wav.samples16, wav.rate, wav.channels);
  }

  // The voice's volume, with its group's, the master volume and mute
  float loudness(const Voice &voice) const {
    if (levels_.mute) {
      return 0;
    }
    return voice.settings.volume * voice.faded * levels_.master *
           (voice.group == Group::Music ? levels_.music : levels_.sounds);
  }
  // (0 only for nothing: a sound softer than the hardware's softest is played at
  // that, not left silent)
  static std::uint8_t hardwareVolume(float volume) {
    const auto steps = static_cast<std::uint8_t>(std::clamp(volume, 0.0f, 1.0f) * 127);
    return volume > 0 ? std::max<std::uint8_t>(steps, 1) : 0;
  }
  static std::uint8_t hardwarePan(float pan) {
    return static_cast<std::uint8_t>(64 + std::clamp(pan, -1.0f, 1.0f) * 63);
  }
  static std::uint16_t hardwareRate(const Sound &sound, float pitch) {
    return static_cast<std::uint16_t>(
        std::clamp(static_cast<float>(sound.rate) * pitch, 1.0f, 65535.0f));
  }

  std::optional<VoiceId> start(const Sound &sound, const std::string &name,
                               const VoiceSettings &settings, Group group, PaddAddress from,
                               Clock::time_point now, std::uint32_t tag = 0) {
    Voice voice{.sound = name,
                .data = &sound,
                .settings = settings,
                .group = group,
                .from = from,
                .tag = tag};
    const std::uint16_t rate = hardwareRate(sound, settings.pitch);
    const SoundChannels::Sample sample{.data = sound.data(),
                                       .bytes = sound.bytes(),
                                       .format = sound.format(),
                                       .rate = rate,
                                       .volume = hardwareVolume(loudness(voice)),
                                       .pan = hardwarePan(settings.pan),
                                       .loop = settings.loop};
    voice.channel = channels_.play(sample);
    // (every channel busy: the sound that matters least gives way, if one does)
    if (voice.channel < 0 && makeRoom(voice.music() ? kMusicContender
                                                    : Contender{.priority = settings.priority,
                                                                .volume = settings.volume})) {
      voice.channel = channels_.play(sample);
    }
    if (voice.channel < 0) {
      return std::nullopt;
    }
    if (!settings.loop) {
      voice.ends = now + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(
                             static_cast<double>(sound.frames()) / rate));
    }
    // A channel the hardware has given again belongs to the new voice now
    std::erase_if(voices_,
                  [&](const auto &entry) { return entry.second.channel == voice.channel; });
    const VoiceId id = nextVoice_++;
    voices_[id] = voice;
    return id;
  }

  // Makes a channel free for a sound that matters as `incoming` does: the
  // sound playing that matters least stopped (whichGivesWay), unless every
  // one matters more; music files are never taken over
  bool makeRoom(const Contender &incoming) {
    std::vector<Contender> playing;
    std::vector<VoiceId> ids; // (oldest first, as voices_ keeps them)
    for (const auto &[id, voice] : voices_) {
      if (!voice.music()) {
        // (one fading out goes first)
        playing.push_back(
            {.priority = voice.fadingSince ? std::uint8_t{0} : voice.settings.priority,
             .volume = voice.settings.volume});
        ids.push_back(id);
      }
    }
    const std::optional<std::size_t> victim = whichGivesWay(playing, incoming);
    if (!victim) {
      return false;
    }
    stopVoice(ids[*victim]);
    return true;
  }

  void apply(const Voice &voice) {
    channels_.set(voice.channel, hardwareVolume(loudness(voice)), hardwarePan(voice.settings.pan),
                  hardwareRate(*voice.data, voice.settings.pitch));
  }

  // The voices fading out a step quieter, those silent by now stopped
  void fade(Clock::time_point now) {
    std::vector<VoiceId> silent;
    for (auto &[id, voice] : voices_) {
      if (!voice.fadingSince) {
        continue;
      }
      const double since = std::chrono::duration<double>(now - *voice.fadingSince).count();
      voice.faded = static_cast<float>(1 - since / kFadeSeconds);
      if (voice.faded <= 0) {
        silent.push_back(id);
      } else {
        apply(voice);
      }
    }
    for (VoiceId id : silent) {
      stopVoice(id);
    }
  }

  // Stops the voices playing sound `name` (the hardware reads its samples
  // while they play) and lets the sound go
  void forget(const std::string &name) {
    std::vector<VoiceId> playing;
    for (const auto &[id, voice] : voices_) {
      if (voice.sound == name) {
        playing.push_back(id);
      }
    }
    for (VoiceId id : playing) {
      stopVoice(id);
    }
    sounds_.erase(name);
  }

  // Keeps `sound` as `name`, replacing (and first stopping) any sound of
  // that name, written out of the CPU's cache (the hardware reads main
  // memory directly)
  const Sound &keep(const std::string &name, Sound sound) {
    forget(name);
    const Sound &kept = sounds_[name] = std::move(sound);
    channels_.flush(kept.data(), kept.bytes());
    return kept;
  }

  // Tells whoever played `voice` that it's done; a music file's sound is let
  // go with it
  void finished(const Voice &voice, VoiceId id) {
    const bool music = voice.music();
    if (finished_) {
      finished_(voice.from,
                VoiceFinished{.name = music ? voice.sound.substr(std::string(kMusicPrefix).size())
                                            : voice.sound,
                              .voice = id});
    }
    if (music) {
      sounds_.erase(voice.sound);
    }
  }

  void stopVoice(VoiceId id) {
    auto voice = voices_.find(id);
    if (voice != voices_.end()) {
      channels_.kill(voice->second.channel);
      const Voice stopped = voice->second;
      voices_.erase(voice);
      finished(stopped, id);
    }
  }

  void stopGroup(Group group) {
    std::vector<VoiceId> stopping;
    for (const auto &[id, voice] : voices_) {
      if (voice.group == group) {
        stopping.push_back(id);
      }
    }
    for (VoiceId id : stopping) {
      stopVoice(id);
    }
  }

  Started startSequence(std::shared_ptr<const MidiSequence> midi, std::uint32_t rate,
                        const std::string &name, const VoiceSettings &settings, PaddAddress from,
                        Clock::time_point now) {
    if (!playable(settings)) {
      return {.error = kNotPlayable};
    }
    stopSequence(); // one at a time
    sequence_ = Sequence{.midi = std::move(midi),
                         .rate = rate,
                         .name = name,
                         .settings = settings,
                         .from = from,
                         .voice = nextVoice_++,
                         .started = now};
    return {.voice = sequence_->voice};
  }

  // Plays the sequence's events that are due at `now`; at its end, starts
  // it over (looping) or reports it finished
  void advanceSequence(Clock::time_point now) {
    if (!sequence_) {
      return;
    }
    Sequence &s = *sequence_;
    const double speed = std::max(s.settings.pitch, 0.01f);
    const auto &events = s.midi->events;
    for (;;) {
      const auto elapsed = static_cast<std::uint64_t>(
          std::chrono::duration<double>(now - s.started).count() * speed * s.rate);
      while (s.next < events.size() && events[s.next].frame <= elapsed) {
        midi(events[s.next].event, now, s.settings);
        ++s.next;
      }
      if (elapsed < s.midi->frames) {
        return;
      }
      if (!s.settings.loop || s.midi->frames == 0) {
        stopSequence();
        return;
      }
      // (round again, its start's events due now too)
      s.started += std::chrono::duration_cast<Clock::duration>(
          std::chrono::duration<double>(s.midi->frames / speed / s.rate));
      s.next = 0;
    }
  }

  // Stops the sequence (its notes ring out) and tells whoever played it
  void stopSequence() {
    if (sequence_) {
      if (finished_) {
        finished_(sequence_->from,
                  VoiceFinished{.name = sequence_->name, .voice = sequence_->voice});
      }
      sequence_.reset();
    }
  }

  SoundChannels &channels_;
  Finished finished_;
  Levels levels_;
  std::map<std::string, Sound> sounds_;
  std::map<VoiceId, Voice> voices_;
  std::optional<Sequence> sequence_;
  VoiceId nextVoice_ = 1;
  Instrument instrument_;
};

} // namespace ScratchPadd::Audio
