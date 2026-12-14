// SoundAnalysis.hpp - measures of a rendered sound, for the sound review
// (sound_review.cpp): how loud it sounds (ITU-R BS.1770's K-weighted
// loudness, as LUFS), where its energy lies (bands, from a Fourier
// transform), how hard it starts (rise time, the biggest step between
// samples at its onset), its DC offset and how much of it clips.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace CosmicHex::SoundReview {

// Interleaved stereo samples at a rate, -1 to 1
struct Stereo {
  std::vector<float> samples;
  std::uint32_t rate = 48000;
  std::size_t frames() const { return samples.size() / 2; }
  double seconds() const { return static_cast<double>(frames()) / rate; }
};

// The share of a sound's energy in each band of frequencies (Hz), 0 to 1
struct Bands {
  double below500 = 0, to2k = 0, to5k = 0, above5k = 0;
  double above6k = 0; // (above what 12,000 samples a second can hold: images)
  double centroidHz = 0;
};

struct Measures {
  double peakDb = -120;          // (dBFS)
  double momentaryMaxLufs = -70; // (the loudest 400 ms, K-weighted: EBU mode M)
  double integratedLufs = -70;   // (gated: a montage's whole loudness)
  Bands bands;
  double riseMs = 0;       // (its envelope from 10% to 90% of its peak)
  double onsetStep = 0;    // (the biggest step between samples in its first 5 ms, over its peak)
  double dcOffset = 0;     // (its mean, over its peak)
  std::size_t clipped = 0; // (samples at full scale)
};

Measures measure(const Stereo &sound);

// The loudness (LUFS) of the loudest 400 ms and of the whole, gated
double momentaryMaxLufs(const Stereo &sound);
double integratedLufs(const Stereo &sound);

// The two channels' average, and its energy by band
std::vector<float> mono(const Stereo &sound);
Bands bandsOf(std::span<const float> mono, std::uint32_t rate);

// How far a coded copy is from the original, in dB (signal to noise),
// over the whole and over its second half (its tail, where a decaying
// sound is quiet and coding noise shows most)
struct CodingNoise {
  double snrDb = 0, tailSnrDb = 0;
};
CodingNoise codingNoise(std::span<const std::int16_t> original,
                        std::span<const std::int16_t> coded);

// Scaled by a gain given in dB
void scale(Stereo &sound, double db);

} // namespace CosmicHex::SoundReview
