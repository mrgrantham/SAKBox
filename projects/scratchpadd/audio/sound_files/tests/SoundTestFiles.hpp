#pragma once

// Sound files made in code, for tests: a WAV file's bytes of any kind, its
// header's numbers changed as asked, and a MIDI file's from its tracks.

#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <numbers>
#include <optional>
#include <string_view>
#include <vector>

namespace SoundTestFiles {

using Bytes = std::vector<std::uint8_t>;

// (more bytes than the number has: the rest nought)
inline void put(Bytes &out, std::uint64_t value, int bytes) {
  for (int i = 0; i < bytes; ++i)
    out.push_back(i < 8 ? static_cast<std::uint8_t>(value >> (8 * i)) : std::uint8_t{0});
}
inline void put(Bytes &out, std::string_view word) {
  out.insert(out.end(), word.begin(), word.end());
}

// A WAV file as asked: `samples` (-1 to 1, interleaved) written as `bits`
// each, whole numbers or floats; what its header says otherwise, if anything
struct Wav {
  std::vector<double> samples;
  std::uint32_t rate = 48000;
  int channels = 1, bits = 16;
  bool floating = false, extensible = false;
  std::optional<std::uint32_t> saysBytes = {}, saysRate = {}; // (a header that lies)
  std::optional<int> saysChannels = {}, saysFormat = {}, saysFrameBytes = {};
  Bytes before = {}; // (a chunk before the samples': what a program says of the file)

  Bytes bytes() const {
    Bytes data;
    for (const double sample : samples) {
      if (floating && bits == 32)
        put(data, std::bit_cast<std::uint32_t>(static_cast<float>(sample)), 4);
      else if (floating)
        put(data, std::bit_cast<std::uint64_t>(sample), 8);
      else if (bits == 8)
        put(data, static_cast<std::uint64_t>(std::llround(sample * 127) + 128), 1);
      else
        put(data, static_cast<std::uint64_t>(std::llround(sample * (std::pow(2.0, bits - 1) - 1))),
            bits / 8);
    }
    const int format = saysFormat.value_or(floating ? 3 : 1);
    Bytes out;
    put(out, "RIFF");
    put(out, 0, 4); // (its whole length: nothing reads it)
    put(out, "WAVEfmt ");
    put(out, extensible ? 40 : 16, 4);
    put(out, static_cast<std::uint64_t>(extensible ? 0xFFFE : format), 2);
    put(out, static_cast<std::uint64_t>(saysChannels.value_or(channels)), 2);
    put(out, saysRate.value_or(rate), 4);
    put(out, static_cast<std::uint64_t>(rate) * channels * bits / 8, 4);
    put(out, static_cast<std::uint64_t>(saysFrameBytes.value_or(channels * bits / 8)), 2);
    put(out, static_cast<std::uint64_t>(bits), 2);
    if (extensible) {
      put(out, 22, 2);
      put(out, static_cast<std::uint64_t>(bits), 2);
      put(out, 0, 4);
      put(out, static_cast<std::uint64_t>(format), 2);
      put(out, 0, 14);
    }
    if (!before.empty()) {
      put(out, "LIST");
      put(out, before.size(), 4);
      out.insert(out.end(), before.begin(), before.end());
      put(out, 0, static_cast<int>(before.size() % 2)); // (padded to an even length)
    }
    put(out, "data");
    put(out, saysBytes.value_or(static_cast<std::uint32_t>(data.size())), 4);
    out.insert(out.end(), data.begin(), data.end());
    return out;
  }
};

// A tone, `seconds` long, at `hertz`, its loudest `peak`
inline std::vector<double> tone(double hertz, double seconds, std::uint32_t rate,
                                double peak = 0.5) {
  std::vector<double> samples(static_cast<std::size_t>(std::lround(seconds * rate)));
  for (std::size_t i = 0; i < samples.size(); ++i)
    samples[i] = peak * std::sin(2 * std::numbers::pi * hertz * static_cast<double>(i) / rate);
  return samples;
}

// How strong `hertz` is in `samples`: a tone there of peak p gives about p
template <typename Samples>
double strengthAt(double hertz, const Samples &samples, std::uint32_t rate, double fullScale = 1) {
  double real = 0, imaginary = 0;
  for (std::size_t i = 0; i < samples.size(); ++i) {
    const double turn = 2 * std::numbers::pi * hertz * static_cast<double>(i) / rate;
    real += static_cast<double>(samples[i]) / fullScale * std::cos(turn);
    imaginary += static_cast<double>(samples[i]) / fullScale * std::sin(turn);
  }
  return 2 * std::hypot(real, imaginary) / static_cast<double>(samples.size());
}

// A MIDI file: its tracks' events as bytes (each a time to wait, then the
// event), the end of each added after `restAtEnd` (a time to wait too)
struct Midi {
  std::vector<Bytes> tracks;
  int format = 1, division = 480;
  Bytes restAtEnd = {0};
  std::optional<int> saysTracks = {};
  std::optional<std::uint32_t> saysTrackBytes = {};

  Bytes bytes() const {
    const auto number = [](Bytes &out, std::uint32_t value, int bytes) {
      for (int i = bytes - 1; i >= 0; --i)
        out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
    };
    Bytes out;
    put(out, "MThd");
    number(out, 6, 4);
    number(out, static_cast<std::uint32_t>(format), 2);
    number(out, static_cast<std::uint32_t>(saysTracks.value_or(static_cast<int>(tracks.size()))),
           2);
    number(out, static_cast<std::uint32_t>(division), 2);
    for (const Bytes &events : tracks) {
      Bytes track = events;
      track.insert(track.end(), restAtEnd.begin(), restAtEnd.end());
      track.insert(track.end(), {0xFF, 0x2F, 0x00});
      put(out, "MTrk");
      number(out, saysTrackBytes.value_or(static_cast<std::uint32_t>(track.size())), 4);
      out.insert(out.end(), track.begin(), track.end());
    }
    return out;
  }
};

} // namespace SoundTestFiles
