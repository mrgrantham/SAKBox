#pragma once

// Measures of a sound's samples for tests: how much of its energy is above
// a frequency (MadeSounds_test's soft sounds, and Cosmic Hex's as played,
// at their pitches)

#include <cstddef>
#include <cstdint>
#include <vector>

#include <cmath>

namespace ScratchPadd::Audio::SoundMeasures {

// How much of a sound's energy is above `hertz` (0 to 1): its spectrum
// worked out directly, each frequency's sum turned by a rotation
inline float energyAbove(const std::vector<float> &samples, std::uint32_t rate, float hertz) {
  const std::size_t n = samples.size();
  double above = 0, all = 0;
  for (std::size_t k = 0; k <= n / 2; ++k) {
    const double angle = 2 * 3.14159265358979 * static_cast<double>(k) / static_cast<double>(n);
    const double turnCos = std::cos(angle), turnSin = std::sin(angle);
    double re = 0, im = 0, c = 1, s = 0;
    for (const float sample : samples) {
      re += sample * c;
      im -= sample * s;
      const double nextC = c * turnCos - s * turnSin;
      s = s * turnCos + c * turnSin;
      c = nextC;
    }
    const double power = re * re + im * im;
    all += power;
    if (static_cast<double>(k) * rate / static_cast<double>(n) >= hertz)
      above += power;
  }
  return all > 0 ? static_cast<float>(above / all) : 0;
}

} // namespace ScratchPadd::Audio::SoundMeasures
