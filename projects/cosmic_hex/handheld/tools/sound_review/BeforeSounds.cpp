#include "BeforeSounds.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace CosmicHex::SoundReview::BeforeSounds {

// (MadeSounds.cpp's recipes as they were, unchanged)
namespace {

constexpr float kTwoPi = 6.2831853f;

// Noise from -1 to 1, the same every time (so a made sound is too)
class Noise {
public:
  float next() {
    state_ ^= state_ << 13;
    state_ ^= state_ >> 17;
    state_ ^= state_ << 5;
    return static_cast<float>(state_) / 2147483648.0f - 1.0f;
  }

private:
  std::uint32_t state_ = 0x9E3779B9u;
};

// `seconds` of samples from `sample(t)`, t in seconds, scaled to peak at 0.9
template <typename Sample>
std::vector<float> make(std::uint32_t sampleRate, float seconds, Sample sample) {
  std::vector<float> samples(static_cast<std::size_t>(seconds * static_cast<float>(sampleRate)));
  float peak = 0;
  for (std::size_t i = 0; i < samples.size(); ++i) {
    samples[i] = sample(static_cast<float>(i) / static_cast<float>(sampleRate));
    peak = std::max(peak, std::abs(samples[i]));
  }
  if (peak > 0) {
    for (float &value : samples) {
      value *= 0.9f / peak;
    }
  }
  return samples;
}

// Rises from 0 to 1 over `seconds`, so a sound doesn't start with a click
float fadeIn(float t, float seconds) { return std::min(1.0f, t / seconds); }

// The game's small sounds are soft (the user's: the first ones had an edge):
// no clicks of raw noise, every one rising over a few milliseconds and
// falling to nothing by its end, their rings below 2.5 kHz, and through a
// gentle low-pass (makeSoft)
namespace {
// A gentle low-pass: two one-pole filters in a row, falling 12 dB an
// octave above `cutoff` Hz, the same at any rate
class LowPass {
public:
  LowPass(float cutoff, std::uint32_t sampleRate)
      : pull_(1 - std::exp(-kTwoPi * cutoff / static_cast<float>(sampleRate))) {}
  float operator()(float in) {
    first_ += pull_ * (in - first_);
    second_ += pull_ * (first_ - second_);
    return second_;
  }

private:
  float pull_, first_ = 0, second_ = 0;
};

// Falls from 1 to 0 over the last `seconds` before `length`, so a sound
// doesn't stop with a click
float fadeOut(float t, float length, float seconds) {
  return std::clamp((length - t) / seconds, 0.0f, 1.0f);
}

// A soft sound: `seconds` of `sample(t)` through the low-pass at
// `cutoff` Hz, rising over `attack` seconds and fading out over its last
// few milliseconds; peaking at 0.9, as every made sound
template <typename Sample>
std::vector<float> makeSoft(std::uint32_t sampleRate, float seconds, float cutoff, float attack,
                            Sample sample) {
  constexpr float kRelease = 0.006f;
  LowPass lowPass(cutoff, sampleRate);
  return make(sampleRate, seconds, [&](float t) {
    return fadeIn(t, attack) * fadeOut(t, seconds, kRelease) * lowPass(sample(t));
  });
}

// A pulse of `length` seconds from `start`: rising over 8 ms, then dying
// to nothing by its end
float pulse(float t, float start, float length) {
  const float into = t - start;
  if (into < 0 || into > length) {
    return 0;
  }
  const float left = 1 - into / length;
  return fadeIn(into, 0.008f) * left * left;
}

// A low hum at `frequency`: a sine with a little of its third harmonic
// (rounder than a square wave's buzz)
float hum(float t, float frequency) {
  const float phase = kTwoPi * frequency * t;
  return std::sin(phase) + 0.2f * std::sin(3 * phase);
}

// A short ring at `frequency` from `start`, rising over `attack` and
// dying away over `decay` seconds (nothing before it starts)
float ringFrom(float t, float start, float frequency, float decay, float attack = 0.0015f) {
  const float into = t - start;
  if (into < 0) {
    return 0;
  }
  return fadeIn(into, attack) * std::exp(-into / decay) * std::sin(kTwoPi * frequency * into);
}

// Noise with its highs taken out (a one-pole filter at `cutoff` Hz): a
// soft rush or tick in place of a click
class SoftNoise {
public:
  SoftNoise(float cutoff, std::uint32_t sampleRate)
      : pull_(1 - std::exp(-kTwoPi * cutoff / static_cast<float>(sampleRate))) {}
  float next() {
    low_ += pull_ * (noise_.next() - low_);
    return low_;
  }

private:
  Noise noise_;
  float pull_, low_ = 0;
};
} // namespace

std::vector<float> tap(std::uint32_t sampleRate) {
  SoftNoise tick(1800, sampleRate);
  return makeSoft(sampleRate, 0.03f, 2500, 0.0015f, [&](float t) {
    const float ring = std::exp(-t / 0.006f) * std::sin(kTwoPi * 1200.0f * t);
    return ring + 0.4f * std::exp(-t / 0.003f) * tick.next();
  });
}

std::vector<float> refusal(std::uint32_t sampleRate) {
  return makeSoft(sampleRate, 0.16f, 1500, 0.008f, [](float t) {
    return pulse(t, 0, 0.065f) * hum(t, 196.0f) + pulse(t, 0.08f, 0.07f) * hum(t, 165.0f);
  });
}

std::vector<float> rattle(std::uint32_t sampleRate) {
  SoftNoise snap(2000, sampleRate), rush(600, sampleRate);
  // (the clicks: when, how high, how loud)
  constexpr std::array<std::array<float, 3>, 6> kClicks{{{0.0f, 1500, 1.0f},
                                                         {0.024f, 1800, 0.7f},
                                                         {0.047f, 1350, 0.9f},
                                                         {0.079f, 1650, 0.6f},
                                                         {0.101f, 1450, 0.8f},
                                                         {0.133f, 1900, 0.5f}}};
  return makeSoft(sampleRate, 0.18f, 2500, 0.001f, [&](float t) {
    const float hiss = snap.next();
    float clicks = 0;
    for (const auto &[at, frequency, loudness] : kClicks) {
      const float tick = t >= at ? hiss * std::exp(-(t - at) / 0.003f) : 0;
      clicks += loudness * (ringFrom(t, at, frequency, 0.008f) + 0.8f * tick);
    }
    // (a soft rush under them, swelling and gone)
    const float swell = std::sin(3.14159265f * t / 0.18f);
    return clicks + 1.2f * rush.next() * swell * swell;
  });
}

std::vector<float> clack(std::uint32_t sampleRate) {
  SoftNoise tick(2000, sampleRate);
  return makeSoft(sampleRate, 0.07f, 3000, 0.001f, [&](float t) {
    return 0.8f * std::exp(-t / 0.003f) * tick.next() + ringFrom(t, 0, 2200.0f, 0.010f) +
           0.8f * ringFrom(t, 0, 950.0f, 0.016f);
  });
}

std::vector<float> flick(std::uint32_t sampleRate) {
  // (papery: noise between about 500 Hz and 2 kHz, what passes one filter
  // but not a lower one)
  SoftNoise rush(2000, sampleRate), low(500, sampleRate);
  return makeSoft(sampleRate, 0.09f, 2000, 0.004f, [&](float t) {
    return std::exp(-t / 0.02f) * (rush.next() - 0.6f * low.next());
  });
}

std::vector<float> ping(std::uint32_t sampleRate) {
  // C6, then the G6 above it, each a soft bell (with a quiet octave above,
  // dying first)
  const auto bell = [](float t, float start, float frequency) {
    return ringFrom(t, start, frequency, 0.06f, 0.004f) +
           0.08f * ringFrom(t, start, 2 * frequency, 0.025f, 0.004f);
  };
  return makeSoft(sampleRate, 0.3f, 2500, 0.004f,
                  [&](float t) { return bell(t, 0, 1046.5f) + 0.9f * bell(t, 0.07f, 1568.0f); });
}

std::vector<float> land(std::uint32_t sampleRate) {
  SoftNoise low(190, sampleRate); // (muffled: only the noise's lows)
  return makeSoft(sampleRate, 0.06f, 2000, 0.003f, [&](float t) {
    return std::exp(-t / 0.012f) * (2.5f * low.next() + 0.6f * std::sin(kTwoPi * 180.0f * t));
  });
}

std::vector<float> place(std::uint32_t sampleRate) {
  SoftNoise tick(2000, sampleRate);
  return makeSoft(sampleRate, 0.14f, 2500, 0.001f, [&](float t) {
    // (a hollow body: two low partials, the higher dying first, and a soft
    // tick as it touches)
    return 0.5f * std::exp(-t / 0.002f) * tick.next() + ringFrom(t, 0, 420.0f, 0.03f) +
           0.35f * ringFrom(t, 0, 1130.0f, 0.012f);
  });
}

std::vector<float> sweep(std::uint32_t sampleRate) {
  Noise noise;
  float low = 0, band = 0;
  const float rate = static_cast<float>(sampleRate);
  return makeSoft(sampleRate, 0.22f, 1600, 0.004f, [&](float t) {
    // (noise through a band rising from 400 Hz to 1.8 kHz, swelling and
    // gone)
    const float centre = 400.0f + 1400.0f * t / 0.22f;
    const float pull = std::min(1.0f, kTwoPi * centre / rate);
    low += pull * (noise.next() - low);
    band += pull * (low - band);
    const float swell = std::sin(3.14159265f * t / 0.22f);
    return (low - band) * swell * swell;
  });
}

} // namespace

std::vector<float> made(std::string_view name, std::uint32_t sampleRate) {
  using Recipe = std::vector<float> (*)(std::uint32_t);
  static constexpr std::pair<std::string_view, Recipe> kRecipes[] = {
      {"tap", tap},   {"refusal", refusal}, {"rattle", rattle}, {"clack", clack}, {"flick", flick},
      {"ping", ping}, {"land", land},       {"place", place},   {"sweep", sweep}};
  for (const auto &[named, recipe] : kRecipes)
    if (named == name)
      return recipe(sampleRate);
  return {};
}

} // namespace CosmicHex::SoundReview::BeforeSounds
