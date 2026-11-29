#pragma once

// A DS's hardware sound channels as a recording (SoundChannels.hpp): what the
// DS's AudioPadd plays through on desktops, so tests on the Mac can check
// what a DS would play. Each call is kept; a channel is busy from a play
// until it's killed or the test says its sound has played out (finish), as
// the hardware frees one by itself. Safe from any thread (the padd plays
// on its own, the test reads on its).

#include <AudioPadd/SoundChannels.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <mutex>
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
  };

  void enable() override { note({.kind = Call::Kind::Enable}); }
  void disable() override { note({.kind = Call::Kind::Disable}); }
  void flush(const void *, std::size_t bytes) override {
    note({.kind = Call::Kind::Flush, .bytes = bytes});
  }
  int play(const Sample &sample) override {
    std::lock_guard lock(mutex_);
    const auto free = std::find(busy_.begin(), busy_.end(), false);
    const int channel = free == busy_.end() ? -1 : static_cast<int>(free - busy_.begin());
    if (channel >= 0) {
      busy_[static_cast<std::size_t>(channel)] = true;
    }
    calls_.push_back({.kind = Call::Kind::Play, .channel = channel, .sample = sample});
    return channel;
  }
  void kill(int channel) override {
    std::lock_guard lock(mutex_);
    free(channel);
    calls_.push_back({.kind = Call::Kind::Kill, .channel = channel});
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

private:
  void note(const Call &call) {
    std::lock_guard lock(mutex_);
    calls_.push_back(call);
  }
  void free(int channel) {
    if (channel >= 0 && channel < kChannels) {
      busy_[static_cast<std::size_t>(channel)] = false;
    }
  }

  mutable std::mutex mutex_;
  std::array<bool, kChannels> busy_{};
  std::vector<Call> calls_;
};

} // namespace ScratchPadd::Audio
