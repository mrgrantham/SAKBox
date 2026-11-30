#pragma once

// The DS's hardware sound channels, as libnds plays them (SoundChannels.hpp):
// what the DS's AudioPadd plays through on a DS

#include <AudioPadd/SoundChannels.hpp>

#include <nds.h>

namespace ScratchPadd::Audio {

class LibndsChannels final : public SoundChannels {
public:
  void enable() override { soundEnable(); }
  void disable() override { soundDisable(); }
  void flush(const void *data, std::size_t bytes) override { DC_FlushRange(data, bytes); }
  int play(const Sample &sample) override {
    return soundPlaySample(sample.data, format(sample.format), sample.bytes, sample.rate,
                           sample.volume, sample.pan, sample.loop, 0);
  }
  void kill(int channel) override { soundKill(channel); }
  void set(int channel, std::uint8_t volume, std::uint8_t pan, std::uint16_t rate) override {
    soundSetVolume(channel, volume);
    soundSetPan(channel, pan);
    soundSetFreq(channel, rate);
  }

private:
  static SoundFormat format(Format format) {
    switch (format) {
    case Format::Pcm8:
      return SoundFormat_8Bit;
    case Format::ImaAdpcm:
      return SoundFormat_ADPCM;
    case Format::Pcm16:
      break;
    }
    return SoundFormat_16Bit;
  }
};

} // namespace ScratchPadd::Audio
