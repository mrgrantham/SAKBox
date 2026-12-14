#include "SoundAnalysis.hpp"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace CosmicHex::SoundReview {

namespace {

constexpr double kPi = std::numbers::pi;

double toDb(double ratio) { return ratio > 0 ? 20 * std::log10(ratio) : -120; }

// A biquad filter, run over a signal in place
struct Biquad {
  double b0, b1, b2, a1, a2;
  void run(std::vector<double> &signal) const {
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    for (double &value : signal) {
      const double y = b0 * value + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
      x2 = x1;
      x1 = value;
      y2 = y1;
      y1 = y;
      value = y;
    }
  }
};

// BS.1770's K-weighting at any rate: its high shelf (the head's effect)
// and high-pass (the RLB curve), designed as the standard's 48 kHz
// coefficients are (bilinear, pre-warped)
Biquad highShelf(double rate) {
  constexpr double kHz = 1681.974450955533, kGainDb = 3.999843853973347, kQ = 0.7071752369554196;
  const double k = std::tan(kPi * kHz / rate);
  const double vh = std::pow(10.0, kGainDb / 20), vb = std::pow(vh, 0.4996667741545416);
  const double a0 = 1 + k / kQ + k * k;
  return {.b0 = (vh + vb * k / kQ + k * k) / a0,
          .b1 = 2 * (k * k - vh) / a0,
          .b2 = (vh - vb * k / kQ + k * k) / a0,
          .a1 = 2 * (k * k - 1) / a0,
          .a2 = (1 - k / kQ + k * k) / a0};
}
Biquad highPass(double rate) {
  constexpr double kHz = 38.13547087602444, kQ = 0.5003270373238773;
  const double k = std::tan(kPi * kHz / rate);
  const double a0 = 1 + k / kQ + k * k;
  return {.b0 = 1, .b1 = -2, .b2 = 1, .a1 = 2 * (k * k - 1) / a0, .a2 = (1 - k / kQ + k * k) / a0};
}

// Each channel K-weighted, then the mean square of each 400 ms block
// (stepped 100 ms: 75% overlap), the two channels summed
std::vector<double> blockPowers(const Stereo &sound) {
  std::vector<double> left(sound.frames()), right(sound.frames());
  for (std::size_t i = 0; i < sound.frames(); ++i) {
    left[i] = sound.samples[2 * i];
    right[i] = sound.samples[2 * i + 1];
  }
  for (std::vector<double> *channel : {&left, &right}) {
    highShelf(sound.rate).run(*channel);
    highPass(sound.rate).run(*channel);
  }
  // (a sound shorter than a block is measured in one, padded with silence)
  const auto block = static_cast<std::size_t>(0.4 * sound.rate);
  const auto step = static_cast<std::size_t>(0.1 * sound.rate);
  std::vector<double> powers;
  for (std::size_t start = 0; start == 0 || start + block <= sound.frames(); start += step) {
    double sum = 0;
    for (std::size_t i = start; i < std::min(start + block, sound.frames()); ++i)
      sum += left[i] * left[i] + right[i] * right[i];
    powers.push_back(sum / static_cast<double>(block));
  }
  return powers;
}

double lufsOf(double power) { return power > 0 ? -0.691 + 10 * std::log10(power) : -70; }

// An in-place radix-2 Fourier transform (its size a power of two)
void fourier(std::vector<std::complex<double>> &values) {
  const std::size_t n = values.size();
  for (std::size_t i = 1, j = 0; i < n; ++i) {
    std::size_t bit = n >> 1;
    for (; j & bit; bit >>= 1)
      j ^= bit;
    j ^= bit;
    if (i < j)
      std::swap(values[i], values[j]);
  }
  for (std::size_t length = 2; length <= n; length <<= 1) {
    const std::complex<double> turn = std::polar(1.0, -2 * kPi / static_cast<double>(length));
    for (std::size_t i = 0; i < n; i += length) {
      std::complex<double> w = 1;
      for (std::size_t k = 0; k < length / 2; ++k) {
        const std::complex<double> even = values[i + k], odd = values[i + k + length / 2] * w;
        values[i + k] = even + odd;
        values[i + k + length / 2] = even - odd;
        w *= turn;
      }
    }
  }
}

} // namespace

std::vector<float> mono(const Stereo &sound) {
  std::vector<float> out(sound.frames());
  for (std::size_t i = 0; i < out.size(); ++i)
    out[i] = 0.5f * (sound.samples[2 * i] + sound.samples[2 * i + 1]);
  return out;
}

double momentaryMaxLufs(const Stereo &sound) {
  const std::vector<double> powers = blockPowers(sound);
  return lufsOf(*std::max_element(powers.begin(), powers.end()));
}

double integratedLufs(const Stereo &sound) {
  const std::vector<double> powers = blockPowers(sound);
  // (BS.1770's gates: blocks under -70 LUFS left out, then those 10 LU
  // under the mean of the rest)
  const auto meanAbove = [&](double gate) {
    double sum = 0;
    std::size_t count = 0;
    for (const double power : powers)
      if (lufsOf(power) > gate) {
        sum += power;
        ++count;
      }
    return count ? sum / static_cast<double>(count) : 0.0;
  };
  return lufsOf(meanAbove(lufsOf(meanAbove(-70)) - 10));
}

Bands bandsOf(std::span<const float> samples, std::uint32_t rate) {
  std::size_t size = 1;
  while (size < samples.size())
    size <<= 1;
  std::vector<std::complex<double>> values(size);
  for (std::size_t i = 0; i < samples.size(); ++i) {
    // (a Hann window over the sound, so its ends don't splash energy about)
    const double window = 0.5 - 0.5 * std::cos(2 * kPi * static_cast<double>(i) /
                                               static_cast<double>(samples.size()));
    values[i] = samples[i] * window;
  }
  fourier(values);
  Bands bands;
  double all = 0, weighted = 0;
  for (std::size_t k = 1; k < size / 2; ++k) {
    const double hz = static_cast<double>(k) * rate / static_cast<double>(size);
    const double energy = std::norm(values[k]);
    all += energy;
    weighted += energy * hz;
    (hz < 500    ? bands.below500
     : hz < 2000 ? bands.to2k
     : hz < 5000 ? bands.to5k
                 : bands.above5k) += energy;
    if (hz >= 6000)
      bands.above6k += energy;
  }
  if (all > 0) {
    for (double *share :
         {&bands.below500, &bands.to2k, &bands.to5k, &bands.above5k, &bands.above6k})
      *share /= all;
    bands.centroidHz = weighted / all;
  }
  return bands;
}

Measures measure(const Stereo &sound) {
  Measures out;
  const std::vector<float> samples = mono(sound);
  double peak = 0, sum = 0;
  for (const float value : sound.samples) {
    peak = std::max(peak, static_cast<double>(std::abs(value)));
    out.clipped += std::abs(value) >= 0.9999f ? 1 : 0;
  }
  for (const float value : samples)
    sum += value;
  if (peak <= 0)
    return out;
  out.peakDb = toDb(peak);
  out.dcOffset = sum / static_cast<double>(samples.size()) / peak;
  out.momentaryMaxLufs = momentaryMaxLufs(sound);
  out.integratedLufs = integratedLufs(sound);
  out.bands = bandsOf(samples, sound.rate);
  // The onset: the first sample above 1% of the peak
  std::size_t onset = 0;
  while (onset < samples.size() && std::abs(samples[onset]) < 0.01 * peak)
    ++onset;
  const auto fiveMs = static_cast<std::size_t>(0.005 * sound.rate);
  float previous = onset > 0 ? samples[onset - 1] : 0;
  for (std::size_t i = onset; i < std::min(samples.size(), onset + fiveMs); ++i) {
    out.onsetStep = std::max(out.onsetStep, std::abs(samples[i] - previous) / peak);
    previous = samples[i];
  }
  // The envelope: the mean square over a millisecond, rooted
  const auto ms = std::max<std::size_t>(1, sound.rate / 1000);
  std::vector<double> envelope(samples.size());
  double window = 0;
  for (std::size_t i = 0; i < samples.size(); ++i) {
    window += samples[i] * samples[i];
    if (i >= ms)
      window -= samples[i - ms] * samples[i - ms];
    envelope[i] = std::sqrt(std::max(0.0, window) / static_cast<double>(ms));
  }
  const auto top = std::max_element(envelope.begin(), envelope.end());
  const auto from = std::find_if(envelope.begin(), top, [&](double e) { return e >= 0.1 * *top; });
  const auto to = std::find_if(from, top + 1, [&](double e) { return e >= 0.9 * *top; });
  out.riseMs = 1000.0 * static_cast<double>(to - from) / sound.rate;
  return out;
}

CodingNoise codingNoise(std::span<const std::int16_t> original,
                        std::span<const std::int16_t> coded) {
  const auto snr = [&](std::size_t from, std::size_t to) {
    double signal = 0, noise = 0;
    for (std::size_t i = from; i < to; ++i) {
      const double difference = static_cast<double>(coded[i]) - original[i];
      signal += static_cast<double>(original[i]) * original[i];
      noise += difference * difference;
    }
    return noise > 0 ? 10 * std::log10(signal / noise) : 120.0;
  };
  const std::size_t n = std::min(original.size(), coded.size());
  return {.snrDb = snr(0, n), .tailSnrDb = snr(n / 2, n)};
}

void scale(Stereo &sound, double db) {
  const auto gain = static_cast<float>(std::pow(10.0, db / 20));
  for (float &value : sound.samples)
    value *= gain;
}

} // namespace CosmicHex::SoundReview
