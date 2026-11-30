#include <ScratchPadd/Audio/ImaAdpcm.hpp>

#include <algorithm>
#include <cstdlib>

namespace ScratchPadd::Audio::ImaAdpcm {

namespace {

constexpr int kStepSizes[89] = {
    7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,   21,    23,
    25,    28,    31,    34,    37,    41,    45,    50,    55,    60,    66,   73,    80,
    88,    97,    107,   118,   130,   143,   157,   173,   190,   209,   230,  253,   279,
    307,   337,   371,   408,   449,   494,   544,   598,   658,   724,   796,  876,   963,
    1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,  2272,  2499,  2749, 3024,  3327,
    3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,  9493, 10442, 11487,
    12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
constexpr int kLastIndex = 88;
constexpr int kIndexChanges[16] = {-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8};

} // namespace

// (as the DS's hardware decodes it, which keeps samples within +-32767)
std::int16_t State::decode(int nibble) {
  const int step = kStepSizes[index];
  int difference = step >> 3;
  if (nibble & 4)
    difference += step;
  if (nibble & 2)
    difference += step >> 1;
  if (nibble & 1)
    difference += step >> 2;
  predicted = std::clamp(predicted + ((nibble & 8) ? -difference : difference), -32767, 32767);
  index = std::clamp(index + kIndexChanges[nibble], 0, kLastIndex);
  return static_cast<std::int16_t>(predicted);
}

int State::encode(int sample) {
  const int step = kStepSizes[index];
  int difference = sample - predicted;
  int nibble = 0;
  if (difference < 0) {
    nibble = 8;
    difference = -difference;
  }
  if (difference >= step) {
    nibble |= 4;
    difference -= step;
  }
  if (difference >= step >> 1) {
    nibble |= 2;
    difference -= step >> 1;
  }
  if (difference >= step >> 2)
    nibble |= 1;
  decode(nibble);
  return nibble;
}

int startingIndex(std::span<const std::int16_t> samples) {
  if (samples.size() < 2)
    return 0;
  const int change = std::abs(samples[1] - samples[0]);
  const auto *nearest = std::lower_bound(std::begin(kStepSizes), std::end(kStepSizes), change);
  return std::min(static_cast<int>(nearest - std::begin(kStepSizes)), kLastIndex);
}

std::vector<std::uint8_t> forDs(std::span<const std::int16_t> samples) {
  if (samples.empty())
    return {};
  State state{.predicted = samples[0], .index = startingIndex(samples)};
  std::vector<std::uint8_t> out{static_cast<std::uint8_t>(samples[0] & 0xFF),
                                static_cast<std::uint8_t>((samples[0] >> 8) & 0xFF),
                                static_cast<std::uint8_t>(state.index), 0};
  for (std::size_t i = 1; i < samples.size(); i += 2) {
    const int low = state.encode(samples[i]);
    const int high = state.encode(i + 1 < samples.size() ? samples[i + 1] : 0);
    out.push_back(static_cast<std::uint8_t>(low | (high << 4)));
  }
  out.resize((out.size() + 3) / 4 * 4); // (whole words: the padding silent nibbles)
  return out;
}

std::vector<std::int16_t> fromDs(std::span<const std::uint8_t> bytes) {
  if (bytes.size() < kDsHeaderBytes)
    return {};
  State state{.predicted = static_cast<std::int16_t>(bytes[0] | (bytes[1] << 8)),
              .index = std::min<int>(bytes[2], kLastIndex)};
  std::vector<std::int16_t> samples{static_cast<std::int16_t>(state.predicted)};
  samples.reserve(dsFrames(bytes.size()));
  for (std::size_t i = kDsHeaderBytes; i < bytes.size(); ++i) {
    samples.push_back(state.decode(bytes[i] & 0x0F));
    samples.push_back(state.decode(bytes[i] >> 4));
  }
  return samples;
}

} // namespace ScratchPadd::Audio::ImaAdpcm
