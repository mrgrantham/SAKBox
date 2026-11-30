#pragma once

// The calls the DS's AudioPadd (HardwareChannelsAudioPadd.hpp) makes of the
// hardware's sound channels, behind a small interface: libnds's on a DS
// (LibndsChannels.hpp), a recording on desktops (RecordingChannels.hpp), so
// tests on the Mac can check what the DS would play, on which channel, at
// what rate, volume and pan.

#include <cstddef>
#include <cstdint>

namespace ScratchPadd::Audio {

class SoundChannels {
public:
  static constexpr int kChannels = 16; // (a DS's)

  // How a sound's samples are kept: 16-bit, 8-bit, or IMA-ADPCM in the
  // DS's layout (ImaAdpcm.hpp), all mono, all played by the hardware as
  // they are
  enum class Format : std::uint8_t { Pcm16, Pcm8, ImaAdpcm };

  // Samples in memory to play on a channel, at `rate` Hz, `volume` 0 to
  // 127 and `pan` 0 (left) to 127 (64 the middle)
  struct Sample {
    const void *data = nullptr;
    std::size_t bytes = 0;
    Format format = Format::Pcm16;
    std::uint16_t rate = 0;
    std::uint8_t volume = 0;
    std::uint8_t pan = 64;
    bool loop = false;
  };

  SoundChannels() = default;
  SoundChannels(const SoundChannels &) = delete;
  SoundChannels &operator=(const SoundChannels &) = delete;
  virtual ~SoundChannels() = default;

  virtual void enable() = 0;
  virtual void disable() = 0;
  // The CPU's cache written out over `bytes` at `data`: the hardware reads
  // main memory itself
  virtual void flush(const void *data, std::size_t bytes) = 0;
  // Plays `sample` on a free channel: which, or -1 when every one is busy
  virtual int play(const Sample &sample) = 0;
  virtual void kill(int channel) = 0;
  virtual void set(int channel, std::uint8_t volume, std::uint8_t pan, std::uint16_t rate) = 0;
};

} // namespace ScratchPadd::Audio
