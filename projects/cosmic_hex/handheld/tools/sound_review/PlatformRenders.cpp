#include "PlatformRenders.hpp"

#include <AudioPadd/HardwareChannelsPlayer.hpp>
#include <AudioPadd/RecordingChannels.hpp>
#include <ScratchPadd/Audio/Engine.hpp>
#include <ScratchPadd/Audio/ImaAdpcm.hpp>
#include <ScratchPadd/Audio/MadeSounds.hpp>
#include <ScratchPadd/Audio/MadeSoundsImaAdpcm.hpp>
#include <ScratchPadd/Audio/MidiSequence.hpp>
#include <ScratchPadd/Audio/Output.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <variant>

namespace CosmicHex::SoundReview {

namespace {

using namespace ScratchPadd::Audio;

constexpr std::uint32_t kDsMixRate = 32768;   // (the DS's mixer)
constexpr std::uint32_t kThreeDsRate = 32728; // (NdspOutput::kRate)
constexpr std::uint32_t kMacRate = 48000;     // (DeviceOutput's)
constexpr double kFrameSeconds = 1.0 / 60;    // (the app's frames: when the DS's player is updated)

// The plays and tune changes in time order, each one or the other
using Event = std::variant<const Play *, const TuneChange *>;
std::vector<Event> eventsOf(const Score &score) {
  std::vector<Event> events;
  events.reserve(score.plays.size() + score.tunes.size());
  for (const Play &play : score.plays)
    events.emplace_back(&play);
  for (const TuneChange &tune : score.tunes)
    events.emplace_back(&tune);
  const auto at = [](const Event &event) {
    return std::visit([](const auto *one) { return one->at; }, event);
  };
  std::stable_sort(events.begin(), events.end(),
                   [&](const Event &a, const Event &b) { return at(a) < at(b); });
  return events;
}
double timeOf(const Event &event) {
  return std::visit([](const auto *one) { return one->at; }, event);
}

std::vector<float> floats(const std::vector<std::int16_t> &samples) {
  std::vector<float> out(samples.size());
  std::transform(samples.begin(), samples.end(), out.begin(),
                 [](std::int16_t value) { return static_cast<float>(value) / 32768.0f; });
  return out;
}

// --------------------------------------------------------------------- DS

// What the recording's calls sounded: each play from its time until its
// channel is killed or played again (or its sound ends), with its settings
// as last set
struct Sounding {
  double from = 0, until = 1e300;
  SoundChannels::Sample sample;
  std::vector<std::pair<double, SoundChannels::Sample>> changes;
};
std::vector<Sounding> soundingsOf(const std::vector<RecordingChannels::Call> &calls) {
  using Kind = RecordingChannels::Call::Kind;
  std::vector<Sounding> all;
  std::array<int, SoundChannels::kChannels> on{}; // (each channel's sounding, plus one: 0 none)
  for (const RecordingChannels::Call &call : calls) {
    if (call.channel < 0 || call.channel >= SoundChannels::kChannels)
      continue;
    int &current = on[static_cast<std::size_t>(call.channel)];
    if (call.kind == Kind::Play || call.kind == Kind::Kill) {
      if (current > 0)
        all[static_cast<std::size_t>(current - 1)].until =
            std::min(all[static_cast<std::size_t>(current - 1)].until, call.at);
      current = 0;
      if (call.kind == Kind::Play) {
        all.push_back({.from = call.at, .sample = call.sample});
        current = static_cast<int>(all.size());
      }
    } else if (call.kind == Kind::Set && current > 0) {
      all[static_cast<std::size_t>(current - 1)].changes.emplace_back(call.at, call.sample);
    }
  }
  return all;
}

// The recording as the DS's hardware plays it: each channel's sample held
// from one to the next at its rate (no interpolation), at its volume (0 to
// 127) and pan (0 to 127: half to each side in the middle), mixed at
// 32,768 Hz and rounded to the 10 bits the DS puts out
Stereo dsHardwareMix(const std::vector<RecordingChannels::Call> &calls, double seconds) {
  Stereo out{.samples = std::vector<float>(2 * static_cast<std::size_t>(seconds * kDsMixRate)),
             .rate = kDsMixRate};
  std::map<const void *, std::vector<std::int16_t>> decoded;
  for (const Sounding &sounding : soundingsOf(calls)) {
    const SoundChannels::Sample &first = sounding.sample;
    if (!first.data || first.format != SoundChannels::Format::ImaAdpcm)
      continue;
    auto &samples = decoded[first.data];
    if (samples.empty())
      samples =
          ImaAdpcm::fromDs(std::span(static_cast<const std::uint8_t *>(first.data), first.bytes));
    SoundChannels::Sample now = first;
    std::size_t change = 0;
    double position = 0;
    for (auto i = static_cast<std::size_t>(std::ceil(sounding.from * kDsMixRate)); i < out.frames();
         ++i) {
      const double t = static_cast<double>(i) / kDsMixRate;
      if (t >= sounding.until)
        break;
      for (; change < sounding.changes.size() && sounding.changes[change].first <= t; ++change) {
        now.rate = sounding.changes[change].second.rate;
        now.volume = sounding.changes[change].second.volume;
        now.pan = sounding.changes[change].second.pan;
      }
      if (position >= static_cast<double>(samples.size())) {
        if (!now.loop)
          break;
        position -= static_cast<double>(samples.size());
      }
      const float value =
          static_cast<float>(samples[static_cast<std::size_t>(position)]) / 32768.0f;
      const float volume = static_cast<float>(now.volume) / 128;
      out.samples[2 * i] += value * volume * static_cast<float>(128 - now.pan) / 128;
      out.samples[2 * i + 1] += value * volume * static_cast<float>(now.pan) / 128;
      position += static_cast<double>(now.rate) / kDsMixRate;
    }
  }
  for (float &value : out.samples)
    value = std::clamp(std::round(value * 512) / 512, -1.0f, 511.0f / 512);
  return out;
}

Stereo renderDs(const Bank &bank, const Score &score) {
  RecordingChannels channels;
  double now = 0;
  channels.setClock([&] { return now; });
  HardwareChannelsPlayer player(channels, {});
  for (const auto &[name, bytes] : bank.imaAdpcm)
    player.load(LoadSoundImaAdpcm{.name = name, .bytes = bytes, .rate = kRate});
  for (const FileSound &file : bank.files)
    player.load(LoadSoundImaAdpcm{.name = file.name, .bytes = file.bytes, .rate = file.rate});
  player.load(LoadSoundImaAdpcm{
      .name = "note", .bytes = MadeSoundsImaAdpcm::note(), .rate = MadeSoundsImaAdpcm::kRate});
  const auto clock = [&] {
    return HardwareChannelsPlayer::Clock::time_point{} +
           std::chrono::duration_cast<HardwareChannelsPlayer::Clock::duration>(
               std::chrono::duration<double>(now));
  };
  double nextFrame = 0;
  const auto framesTo = [&](double t) {
    for (; nextFrame <= t; nextFrame += kFrameSeconds) {
      now = nextFrame;
      player.update(clock());
    }
    now = t;
  };
  for (const Event &event : eventsOf(score)) {
    framesTo(timeOf(event));
    if (const auto *play = std::get_if<const Play *>(&event))
      player.play(PlaySound{.name = (*play)->sound, .settings = (*play)->settings}, {}, clock());
    else if (const TuneChange *tune = *std::get_if<const TuneChange *>(&event); tune->play)
      player.play(*tune->play, {}, clock());
    else
      player.stopMusic();
  }
  framesTo(score.seconds);
  return dsHardwareMix(channels.calls(), score.seconds);
}

// ------------------------------------------------------------ 3DS and Mac

// The sounds loaded as the mixing AudioPadd loaded the version's game's:
// decoded from the DS's IMA-ADPCM at its rate (Before), or made from their
// recipes at the mixer's rate (the game's now: LoadMadeSound)
void loadSounds(Engine &engine, const Bank &bank) {
  for (const FileSound &file : bank.files) {
    std::vector<std::int16_t> samples(file.bytes.size() / 2);
    for (std::size_t i = 0; i < samples.size(); ++i)
      samples[i] = static_cast<std::int16_t>(file.bytes[2 * i] | (file.bytes[2 * i + 1] << 8));
    const std::vector<float> asFloats = floats(samples);
    engine.loadSamples(file.name, asFloats.data(), asFloats.size(), file.rate, 1);
  }
  const bool madeAtLoad = bank.version != Version::Before;
  const std::uint32_t rate = engine.sampleRate();
  for (const auto &[name, bytes] : bank.imaAdpcm) {
    const std::vector<float> samples =
        madeAtLoad ? recipe(bank.version, name, rate) : floats(ImaAdpcm::fromDs(bytes));
    engine.loadSamples(name, samples.data(), samples.size(), madeAtLoad ? rate : kRate, 1);
  }
  const std::vector<float> note =
      madeAtLoad ? MadeSounds::note(rate) : floats(ImaAdpcm::fromDs(MadeSoundsImaAdpcm::note()));
  engine.loadSamples("note", note.data(), note.size(),
                     madeAtLoad ? rate : MadeSoundsImaAdpcm::kRate, 1);
}

Stereo renderMixer(const Bank &bank, const Score &score, std::uint32_t rate, bool sixteenBit) {
  OfflineOutput output(rate);
  Engine engine(output);
  std::string error;
  if (!engine.start(error))
    std::fprintf(stderr, "the engine didn't start: %s\n", error.c_str());
  loadSounds(engine, bank);

  Stereo out{.samples = std::vector<float>(2 * static_cast<std::size_t>(score.seconds * rate)),
             .rate = rate};
  std::size_t done = 0;
  const auto renderTo = [&](double t) {
    const auto to = std::min(out.frames(), static_cast<std::size_t>(t * rate));
    while (done < to) {
      const auto block = static_cast<std::uint32_t>(std::min<std::size_t>(256, to - done));
      output.render(out.samples.data() + 2 * done, block);
      engine.update();
      done += block;
    }
  };
  std::optional<VoiceId> music;
  for (const Event &event : eventsOf(score)) {
    renderTo(timeOf(event));
    if (const auto *play = std::get_if<const Play *>(&event)) {
      engine.play((*play)->sound, (*play)->settings);
      continue;
    }
    const TuneChange &tune = **std::get_if<const TuneChange *>(&event);
    if (music)
      engine.stop(*music);
    music.reset();
    if (tune.play)
      music = engine.playMidi(retimed(*tune.play->sequence, tune.play->rate, rate),
                              tune.play->settings, error);
  }
  renderTo(score.seconds);
  if (sixteenBit)
    for (float &value : out.samples)
      value = std::round(std::clamp(value, -1.0f, 1.0f) * 32767) / 32767;
  return out;
}

} // namespace

std::string_view nameOf(Platform platform) {
  constexpr std::array<std::string_view, 3> kNames{"ds", "3ds", "mac"};
  return kNames[static_cast<std::size_t>(platform)];
}

std::size_t Bank::bytes() const {
  std::size_t all = 0;
  for (const auto &[name, bytes] : imaAdpcm)
    all += bytes.size();
  return all;
}

Bank makeBank(Version version) {
  Bank bank{.version = version};
  for (const std::string_view name : soundsOf(version)) {
    std::vector<std::int16_t> samples;
    for (const float sample : recipe(version, name, kRate))
      samples.push_back(
          static_cast<std::int16_t>(std::lround(std::clamp(sample, -1.0f, 1.0f) * 32767)));
    bank.imaAdpcm.emplace(name, ImaAdpcm::forDs(samples));
    bank.pcm16.emplace(name, std::move(samples));
  }
  return bank;
}

Stereo render(Platform platform, const Bank &bank, const Score &score) {
  switch (platform) {
  case Platform::Ds:
    return renderDs(bank, score);
  case Platform::ThreeDs:
    return renderMixer(bank, score, kThreeDsRate, true);
  case Platform::Mac:
    break;
  }
  return renderMixer(bank, score, kMacRate, false);
}

} // namespace CosmicHex::SoundReview
