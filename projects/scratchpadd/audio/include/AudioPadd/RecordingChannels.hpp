#pragma once

// A DS's hardware sound channels as a recording (SoundChannels.hpp): what the
// DS's AudioPadd plays through on desktops, so tests on the Mac can check
// what a DS would play. Each call is kept; a channel is busy from a play
// until it's killed or the test says its sound has played out (finish), as
// the hardware frees one by itself. Safe from any thread (the padd plays
// on its own, the test reads on its).
//
// Given a clock (setClock), each call is kept with its time, a channel is
// free again once its sound has played out, and the recording can be
// heard: mixDown() plays it as the DS's channels would, into stereo
// samples (scripted_play --listen: a game's sounds on the Mac).

#include <AudioPadd/SoundChannels.hpp>
#include <ScratchPadd/Audio/ImaAdpcm.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <iterator>
#include <limits>
#include <mutex>
#include <span>
#include <vector>

namespace ScratchPadd::Audio {

class RecordingChannels final : public SoundChannels {
public:
  struct Call {
    enum class Kind : std::uint8_t { Enable, Disable, Flush, Play, Kill, Set };
    Kind kind = Kind::Play;
    int channel = -1;      // (Play: the channel given, -1 when none was free)
    Sample sample{};       // (Play: what; Set: its volume, pan and rate)
    std::size_t bytes = 0; // (Flush)
    double at = 0;         // (with a clock: when, in its seconds)
  };

  // The time now, in seconds, from here on (see above)
  void setClock(std::function<double()> clock) {
    std::lock_guard lock(mutex_);
    clock_ = std::move(clock);
  }

  void enable() override { note({.kind = Call::Kind::Enable}); }
  void disable() override { note({.kind = Call::Kind::Disable}); }
  void flush(const void *, std::size_t bytes) override {
    note({.kind = Call::Kind::Flush, .bytes = bytes});
  }
  int play(const Sample &sample) override {
    std::lock_guard lock(mutex_);
    const double now = clock_ ? clock_() : 0;
    if (clock_) {
      // (the sounds played out by now: their channels free, as the hardware's)
      for (std::size_t c = 0; c < busy_.size(); ++c) {
        busy_[c] = busy_[c] && endsAt_[c] > now;
      }
    }
    const auto free = std::find(busy_.begin(), busy_.end(), false);
    const int channel = free == busy_.end() ? -1 : static_cast<int>(free - busy_.begin());
    if (channel >= 0) {
      busy_[static_cast<std::size_t>(channel)] = true;
      endsAt_[static_cast<std::size_t>(channel)] =
          sample.loop || sample.rate == 0 ? std::numeric_limits<double>::infinity()
                                          : now + static_cast<double>(frames(sample)) / sample.rate;
    }
    calls_.push_back({.kind = Call::Kind::Play, .channel = channel, .sample = sample, .at = now});
    return channel;
  }
  void kill(int channel) override {
    std::lock_guard lock(mutex_);
    free(channel);
    calls_.push_back({.kind = Call::Kind::Kill, .channel = channel, .at = clock_ ? clock_() : 0});
  }
  void set(int channel, std::uint8_t volume, std::uint8_t pan, std::uint16_t rate) override {
    note({.kind = Call::Kind::Set,
          .channel = channel,
          .sample = {.rate = rate, .volume = volume, .pan = pan}});
  }

  // A channel's sound has played out: it's free again
  void finish(int channel) {
    std::lock_guard lock(mutex_);
    free(channel);
  }
  bool busy(int channel) const {
    std::lock_guard lock(mutex_);
    return channel >= 0 && channel < kChannels && busy_[static_cast<std::size_t>(channel)];
  }
  // Every call so far, and the plays among them that got a channel
  std::vector<Call> calls() const {
    std::lock_guard lock(mutex_);
    return calls_;
  }
  std::vector<Call> played() const {
    std::lock_guard lock(mutex_);
    std::vector<Call> plays;
    std::copy_if(calls_.begin(), calls_.end(), std::back_inserter(plays), [](const Call &call) {
      return call.kind == Call::Kind::Play && call.channel >= 0;
    });
    return plays;
  }

  // The recording (made with a clock) as the DS's channels would play it:
  // `seconds` of stereo 16-bit samples at `rate`, interleaved, from the
  // clock's 0. Each play sounds from its time until its channel is killed
  // or played again, or its sound ends (a loop: on till then), at its rate,
  // volume and pan as last set; the channels add up, clipped. (The samples
  // played must still be where they were.)
  std::vector<std::int16_t> mixDown(std::uint32_t rate, double seconds) const {
    std::lock_guard lock(mutex_);
    std::vector<float> mix(2 * static_cast<std::size_t>(seconds * rate), 0.0f);
    for (const Sounding &sounding : soundings()) {
      mixIn(sounding, rate, mix);
    }
    std::vector<std::int16_t> out(mix.size());
    std::transform(mix.begin(), mix.end(), out.begin(), [](float sample) {
      return static_cast<std::int16_t>(std::lround(std::clamp(sample, -1.0f, 1.0f) * 32767));
    });
    return out;
  }

private:
  // A play as it sounded: from when until when, and its settings from when
  struct Sounding {
    double from = 0, until = std::numeric_limits<double>::infinity();
    Sample sample;
    std::vector<std::pair<double, Sample>> changes; // (Set: its volume, pan and rate)
  };

  static std::size_t frames(const Sample &sample) {
    switch (sample.format) {
    case Format::Pcm8:
      return sample.bytes;
    case Format::ImaAdpcm:
      return ImaAdpcm::dsFrames(sample.bytes);
    case Format::Pcm16:
      break;
    }
    return sample.bytes / 2;
  }

  // A sample's sound, 16-bit, as the hardware plays it
  static std::vector<std::int16_t> decoded(const Sample &sample) {
    const auto *bytes = static_cast<const std::uint8_t *>(sample.data);
    if (!bytes) {
      return {};
    }
    switch (sample.format) {
    case Format::Pcm8: {
      std::vector<std::int16_t> out(sample.bytes);
      for (std::size_t i = 0; i < sample.bytes; ++i) {
        out[i] = static_cast<std::int16_t>(static_cast<std::int8_t>(bytes[i]) * 256);
      }
      return out;
    }
    case Format::ImaAdpcm:
      return ImaAdpcm::fromDs(std::span(bytes, sample.bytes));
    case Format::Pcm16:
      break;
    }
    std::vector<std::int16_t> out(sample.bytes / 2);
    std::memcpy(out.data(), bytes, out.size() * 2);
    return out;
  }

  // The calls as sounds, each from its play to its end
  std::vector<Sounding> soundings() const {
    std::vector<Sounding> all;
    std::array<int, kChannels> on{}; // (each channel's sounding, plus one: 0 none)
    for (const Call &call : calls_) {
      if (call.channel < 0 || call.channel >= kChannels) {
        continue;
      }
      int &current = on[static_cast<std::size_t>(call.channel)];
      if (call.kind == Call::Kind::Play || call.kind == Call::Kind::Kill) {
        if (current > 0) {
          Sounding &was = all[static_cast<std::size_t>(current - 1)];
          was.until = std::min(was.until, call.at);
        }
        current = 0;
        if (call.kind == Call::Kind::Play) {
          all.push_back({.from = call.at, .sample = call.sample});
          current = static_cast<int>(all.size());
        }
      } else if (call.kind == Call::Kind::Set && current > 0) {
        all[static_cast<std::size_t>(current - 1)].changes.emplace_back(call.at, call.sample);
      }
    }
    return all;
  }

  // One sound added to `mix` (stereo at `rate`), read at its rate with a
  // linear step between samples, panned as the hardware pans
  static void mixIn(const Sounding &sounding, std::uint32_t rate, std::vector<float> &mix) {
    const std::vector<std::int16_t> samples = decoded(sounding.sample);
    if (samples.empty()) {
      return;
    }
    Sample now = sounding.sample;
    std::size_t change = 0;
    double position = 0;
    const auto frames = mix.size() / 2;
    for (auto i = static_cast<std::size_t>(std::ceil(sounding.from * rate)); i < frames; ++i) {
      const double t = static_cast<double>(i) / rate;
      if (t >= sounding.until) {
        break;
      }
      for (; change < sounding.changes.size() && sounding.changes[change].first <= t; ++change) {
        const Sample &set = sounding.changes[change].second;
        now.rate = set.rate;
        now.volume = set.volume;
        now.pan = set.pan;
      }
      if (position >= static_cast<double>(samples.size())) {
        if (!now.loop) {
          break;
        }
        position -= static_cast<double>(samples.size());
      }
      const auto at = static_cast<std::size_t>(position);
      const double between = position - static_cast<double>(at);
      const double next = at + 1 < samples.size() ? samples[at + 1] : 0;
      const auto value =
          static_cast<float>((samples[at] + between * (next - samples[at])) / 32768.0);
      const float volume = static_cast<float>(now.volume) / 127;
      const float right = static_cast<float>(now.pan) / 127;
      mix[2 * i] += value * volume * (1 - right);
      mix[2 * i + 1] += value * volume * right;
      position += static_cast<double>(now.rate) / rate;
    }
  }

  void note(Call call) {
    std::lock_guard lock(mutex_);
    call.at = clock_ ? clock_() : 0;
    calls_.push_back(call);
  }
  void free(int channel) {
    if (channel >= 0 && channel < kChannels) {
      busy_[static_cast<std::size_t>(channel)] = false;
    }
  }

  mutable std::mutex mutex_;
  std::array<bool, kChannels> busy_{};
  std::array<double, kChannels> endsAt_{}; // (with a clock: when each channel's sound ends)
  std::vector<Call> calls_;
  std::function<double()> clock_;
};

} // namespace ScratchPadd::Audio
