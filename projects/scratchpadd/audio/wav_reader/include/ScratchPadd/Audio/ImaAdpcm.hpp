#pragma once

// IMA-ADPCM: 16-bit samples as 4 bits each, a quarter of their size, with
// integer arithmetic only. Each nibble says how far the next sample is from
// the last, in steps that grow and shrink with the sound (Wav's IMA-ADPCM
// files read and write it in blocks).
//
// The Nintendo DS's sound hardware plays it as it is, from memory, in its
// own layout (forDs): a 4-byte header (the first sample, little-endian 16
// bits, then the first step's index), then two samples a byte, the earlier
// in the low nibble, the whole a multiple of 4 bytes (the hardware counts
// words). The DS's AudioPadd plays a sound in that layout from where it is,
// compiled into the program, without a copy.
//
//   std::vector<std::uint8_t> packed = ImaAdpcm::forDs(samples);
//   std::vector<std::int16_t> heard = ImaAdpcm::fromDs(packed); // (as a DS plays it)

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace ScratchPadd::Audio::ImaAdpcm {

// The decoder's state between samples: the last sample, and the step's
// index (0 to 88)
struct State {
  int predicted = 0;
  int index = 0;

  // The next sample from `nibble`
  std::int16_t decode(int nibble);
  // The nibble that comes nearest `sample`, decoded as a reader will
  int encode(int sample);
};

// The step index whose step is nearest the first change in `samples`: a
// good start, so the first samples aren't lost while the steps grow
int startingIndex(std::span<const std::int16_t> samples);

// `samples` in the DS's layout, and back (the frames as a DS plays them;
// padding included, as silence)
inline constexpr std::size_t kDsHeaderBytes = 4;
std::vector<std::uint8_t> forDs(std::span<const std::int16_t> samples);
std::vector<std::int16_t> fromDs(std::span<const std::uint8_t> bytes);
// How many frames that many bytes in the DS's layout hold
constexpr std::size_t dsFrames(std::size_t bytes) {
  return bytes > kDsHeaderBytes ? 1 + 2 * (bytes - kDsHeaderBytes) : 0;
}

} // namespace ScratchPadd::Audio::ImaAdpcm
