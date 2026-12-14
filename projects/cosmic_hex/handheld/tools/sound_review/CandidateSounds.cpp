#include "CandidateSounds.hpp"

#include <ScratchPadd/Audio/MadeSounds.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <numbers>
#include <string>

namespace CosmicHex::SoundReview::CandidateSounds {

namespace {

namespace Made = ScratchPadd::Audio::MadeSounds;

constexpr float kTwoPi = 2 * std::numbers::pi_v<float>;

// The notes of D minor the warm sounds are tuned to (Hz)
constexpr float kD3 = 146.83f, kF3 = 174.61f, kA3 = 220.0f, kD4 = 293.66f, kD5 = 587.33f,
                kF5 = 698.46f, kG5 = 783.99f, kA5 = 880.0f, kC6 = 1046.5f, kD6 = 1174.66f;

// Scaled to peak at 0.9, as every made sound is
std::vector<float> peaked(std::vector<float> samples) {
  float peak = 0;
  for (const float value : samples)
    peak = std::max(peak, std::abs(value));
  if (peak > 0)
    for (float &value : samples)
      value *= 0.9f / peak;
  return samples;
}

// `seconds` of `sample(t)`, t in seconds, peaked
template <typename Sample>
std::vector<float> make(std::uint32_t rate, float seconds, Sample sample) {
  std::vector<float> samples(static_cast<std::size_t>(seconds * static_cast<float>(rate)));
  for (std::size_t i = 0; i < samples.size(); ++i)
    samples[i] = sample(static_cast<float>(i) / static_cast<float>(rate));
  return peaked(std::move(samples));
}

// A gentle low-pass: two one-pole filters in a row (12 dB an octave above
// `cutoff` Hz), as MadeSounds' own
class LowPass {
public:
  LowPass(float cutoff, std::uint32_t rate)
      : pull_(1 - std::exp(-kTwoPi * cutoff / static_cast<float>(rate))) {}
  float operator()(float in) {
    first_ += pull_ * (in - first_);
    second_ += pull_ * (first_ - second_);
    return second_;
  }

private:
  float pull_, first_ = 0, second_ = 0;
};

// Noise from -1 to 1, the same every time
class Noise {
public:
  float next() {
    state_ ^= state_ << 13;
    state_ ^= state_ >> 17;
    state_ ^= state_ << 5;
    return static_cast<float>(state_) / 2147483648.0f - 1.0f;
  }

private:
  std::uint32_t state_ = 0x2545F491u;
};

// Rises from 0 to 1 over `seconds` along half a cosine: no corner at the
// start or at the top, as a straight ramp has
float easeIn(float t, float seconds) {
  if (t >= seconds)
    return 1;
  return 0.5f - 0.5f * std::cos(std::numbers::pi_v<float> * std::max(0.0f, t) / seconds);
}

// A mallet's ring at `frequency` from `start`: eased in over `attack`,
// dying away over `decay` seconds
float ring(float t, float start, float frequency, float decay, float attack) {
  const float into = t - start;
  if (into < 0)
    return 0;
  return easeIn(into, attack) * std::exp(-into / decay) * std::sin(kTwoPi * frequency * into);
}

// ------------------------------------------------------------------ gentle

// How each of the game's sounds is made gentler: the second low-pass's
// cutoff (Hz), and how long its start is eased in and its end faded out
struct Gentler {
  float cutoff, easeIn, fadeOut;
};
const std::map<std::string, Gentler, std::less<>> kGentler = {
    {"tap", {1400, 0.003f, 0.008f}},    {"refusal", {900, 0.012f, 0.02f}},
    {"rattle", {1300, 0.003f, 0.015f}}, {"clack", {1400, 0.003f, 0.012f}},
    {"flick", {1100, 0.008f, 0.015f}},  {"ping", {1700, 0.006f, 0.04f}},
    {"land", {800, 0.004f, 0.012f}},    {"place", {1300, 0.003f, 0.02f}},
    {"sweep", {1000, 0.02f, 0.04f}},
};

// ------------------------------------------------------------------- warm

// A wooden tap: a marimba's bar (its fundamental, and its fourth partial
// faint and short) and a soft tick of low noise as the mallet lands
std::vector<float> warmTap(std::uint32_t rate) {
  Noise noise;
  LowPass tick(900, rate), soften(2500, rate);
  return make(rate, 0.05f, [&](float t) {
    const float bar =
        ring(t, 0, kD5, 0.016f, 0.002f) + 0.12f * ring(t, 0, 3.93f * kD5, 0.004f, 0.002f);
    return soften(bar + 0.2f * easeIn(t, 0.001f) * std::exp(-t / 0.002f) * tick(noise.next())) *
           (1 - easeIn(t - 0.04f, 0.01f));
  });
}

// "No": two soft low notes falling a minor third (A3 to F3), each a sine
// with a little of its octave: rounder than a hum's odd harmonics
std::vector<float> warmRefusal(std::uint32_t rate) {
  LowPass soften(1200, rate);
  const auto note = [](float t, float start, float frequency) {
    const float into = t - start;
    if (into < 0 || into > 0.085f)
      return 0.0f;
    const float phase = kTwoPi * frequency * into;
    return easeIn(into, 0.01f) * (1 - easeIn(into - 0.055f, 0.03f)) *
           (std::sin(phase) + 0.15f * std::sin(2 * phase));
  };
  return make(rate, 0.17f,
              [&](float t) { return soften(note(t, 0, kA3) + 0.9f * note(t, 0.08f, kF3)); });
}

// The dice thrown: six wooden clicks at the game's times and loudnesses,
// each a short marimba note of D minor's pentatonic, over a soft low rush
std::vector<float> warmRattle(std::uint32_t rate) {
  Noise noise;
  LowPass rush(500, rate), soften(2200, rate);
  struct Click {
    float at, frequency, loudness;
  };
  constexpr Click kClicks[] = {{0.0f, kA5, 1.0f},   {0.024f, kD6, 0.7f}, {0.047f, kG5, 0.9f},
                               {0.079f, kC6, 0.6f}, {0.101f, kF5, 0.8f}, {0.133f, kA5, 0.5f}};
  return make(rate, 0.18f, [&](float t) {
    float clicks = 0;
    for (const Click &click : kClicks)
      clicks += click.loudness * ring(t, click.at, click.frequency, 0.009f, 0.0015f);
    const float swell = std::sin(std::numbers::pi_v<float> * t / 0.18f);
    return soften(clicks + 0.8f * rush(noise.next()) * swell * swell);
  });
}

// A die knocking: a wood block (D5, and a fifth above it dying first) and
// a soft thump of low noise
std::vector<float> warmClack(std::uint32_t rate) {
  Noise noise;
  LowPass thump(700, rate), soften(2200, rate);
  return make(rate, 0.07f, [&](float t) {
    const float block = ring(t, 0, kD5, 0.014f, 0.0015f) + 0.35f * ring(t, 0, kA5, 0.008f, 0.0015f);
    return soften(block + 0.5f * easeIn(t, 0.001f) * std::exp(-t / 0.003f) * thump(noise.next())) *
           (1 - easeIn(t - 0.055f, 0.015f));
  });
}

// A card flicked: a papery swish, noise between about 400 Hz and 1.4 kHz,
// eased in over 8 ms
std::vector<float> warmFlick(std::uint32_t rate) {
  Noise noise;
  LowPass high(1400, rate), low(400, rate), soften(1500, rate);
  return make(rate, 0.09f, [&](float t) {
    const float hiss = noise.next();
    return easeIn(t, 0.008f) * std::exp(-t / 0.025f) * soften(high(hiss) - 0.7f * low(hiss)) *
           (1 - easeIn(t - 0.075f, 0.015f));
  });
}

// The roll's result: two soft mallet notes up a fifth (D5, then A5), each
// with its fourth partial faint and gone first, as a vibraphone's bar
std::vector<float> warmPing(std::uint32_t rate) {
  LowPass soften(2400, rate);
  const auto bar = [](float t, float start, float frequency) {
    return ring(t, start, frequency, 0.09f, 0.005f) +
           0.06f * ring(t, start, 4 * frequency, 0.015f, 0.005f);
  };
  return make(rate, 0.3f, [&](float t) {
    return soften(bar(t, 0, kD5) + 0.85f * bar(t, 0.07f, kA5)) * (1 - easeIn(t - 0.26f, 0.04f));
  });
}

// A card landing: a soft low thud, a sine falling from A3 to D3 and a puff
// of low noise
std::vector<float> warmLand(std::uint32_t rate) {
  Noise noise;
  LowPass puff(250, rate), soften(1200, rate);
  float phase = 0;
  const float step = kTwoPi / static_cast<float>(rate);
  return make(rate, 0.06f, [&](float t) {
    phase += step * (kD3 + (kA3 - kD3) * std::exp(-t / 0.01f));
    return soften(easeIn(t, 0.003f) * std::exp(-t / 0.014f) *
                  (std::sin(phase) + 1.5f * puff(noise.next()))) *
           (1 - easeIn(t - 0.048f, 0.012f));
  });
}

// A piece built: a hollow wooden tock (D4, its fourth partial faint and
// short) and a soft touch of noise as it lands
std::vector<float> warmPlace(std::uint32_t rate) {
  Noise noise;
  LowPass touch(1000, rate), soften(2000, rate);
  return make(rate, 0.14f, [&](float t) {
    const float tock =
        ring(t, 0, kD4, 0.035f, 0.002f) + 0.25f * ring(t, 0, 3.93f * kD4, 0.008f, 0.002f);
    return soften(tock + 0.3f * easeIn(t, 0.001f) * std::exp(-t / 0.002f) * touch(noise.next())) *
           (1 - easeIn(t - 0.12f, 0.02f));
  });
}

// A banner sweeping in: a breath of noise through a band rising from about
// 300 Hz to 900 Hz, swelling and gone
std::vector<float> warmSweep(std::uint32_t rate) {
  Noise noise;
  LowPass soften(1000, rate);
  float low = 0, band = 0;
  const float perSecond = static_cast<float>(rate);
  return make(rate, 0.22f, [&](float t) {
    const float centre = 300.0f + 600.0f * t / 0.22f;
    const float pull = std::min(1.0f, kTwoPi * centre / perSecond);
    low += pull * (noise.next() - low);
    band += 0.5f * pull * (low - band);
    const float swell = std::sin(std::numbers::pi_v<float> * t / 0.22f);
    return soften(low - band) * swell * swell;
  });
}

} // namespace

std::vector<float> current(std::string_view name, std::uint32_t rate) {
  const std::map<std::string, std::function<std::vector<float>(std::uint32_t)>, std::less<>> kMade =
      {{"tap", Made::tap},     {"refusal", Made::refusal}, {"rattle", Made::rattle},
       {"clack", Made::clack}, {"flick", Made::flick},     {"ping", Made::ping},
       {"land", Made::land},   {"place", Made::place},     {"sweep", Made::sweep}};
  const auto made = kMade.find(name);
  return made == kMade.end() ? std::vector<float>{} : made->second(rate);
}

std::vector<float> gentle(std::string_view name, std::uint32_t rate) {
  const auto how = kGentler.find(name);
  if (how == kGentler.end())
    return {};
  std::vector<float> samples = current(name, rate);
  LowPass lowPass(how->second.cutoff, rate);
  const float length = static_cast<float>(samples.size()) / static_cast<float>(rate);
  for (std::size_t i = 0; i < samples.size(); ++i) {
    const float t = static_cast<float>(i) / static_cast<float>(rate);
    samples[i] = easeIn(t, how->second.easeIn) * easeIn(length - t, how->second.fadeOut) *
                 lowPass(samples[i]);
  }
  return peaked(std::move(samples));
}

std::vector<float> warm(std::string_view name, std::uint32_t rate) {
  const std::map<std::string, std::function<std::vector<float>(std::uint32_t)>, std::less<>> kWarm =
      {{"tap", warmTap},     {"refusal", warmRefusal}, {"rattle", warmRattle},
       {"clack", warmClack}, {"flick", warmFlick},     {"ping", warmPing},
       {"land", warmLand},   {"place", warmPlace},     {"sweep", warmSweep}};
  const auto made = kWarm.find(name);
  return made == kWarm.end() ? std::vector<float>{} : made->second(rate);
}

} // namespace CosmicHex::SoundReview::CandidateSounds
