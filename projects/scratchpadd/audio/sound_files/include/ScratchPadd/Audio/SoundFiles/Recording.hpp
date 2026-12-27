#pragma once

// A person's sound file, read and made ready for a game to carry: for the
// programs that pack a project's sounds as it's built (SoundFolder.hpp), on
// the build machine only, where float is quick. (Wav::read is the DS's own:
// integers, 8- and 16-bit.)
//
// The file is someone's own, so nothing in it is trusted: its sizes, its
// rate and its channels are checked before they're used, and what's wrong is
// said in words for them, to follow the file's name ("is 4.1 s long, ...").
//
//   std::string problem;
//   if (const auto sound = readWav(bytes, 2.0, problem))
//     const std::vector<std::int16_t> samples = madeReady(*sound, 12000);

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace ScratchPadd::Audio::SoundFiles {

// A sound, its channels averaged into one, -1 to 1 (a float file's may go
// past that)
struct Recording {
  std::vector<float> samples;
  std::uint32_t rate = 0;
  double seconds() const { return rate ? static_cast<double>(samples.size()) / rate : 0; }
};

// A WAV file's bytes: 8, 16, 24 or 32 bits a sample, or 32 or 64 as float,
// at any rate from 1,000 to 400,000 a second, any number of channels, up to
// `mostSeconds` long; or nothing, and why
std::optional<Recording> readWav(std::span<const std::uint8_t> file, double mostSeconds,
                                 std::string &problem);

// `samples` at another rate, the same sound: what the new rate can't hold is
// taken out rather than folded back as noise (a windowed sinc)
std::vector<float> resampled(std::span<const float> samples, std::uint32_t from, std::uint32_t to);

// A recording as a game carries it: at `rate`, 16-bit, faded in and out in a
// moment, so one cut from the middle of another doesn't click, and brought
// down to fit if it went past full scale; never made louder
std::vector<std::int16_t> madeReady(const Recording &recording, std::uint32_t rate);

} // namespace ScratchPadd::Audio::SoundFiles
