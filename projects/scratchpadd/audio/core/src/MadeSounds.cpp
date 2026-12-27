#include <ScratchPadd/Audio/MadeSounds.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace ScratchPadd::Audio::MadeSounds {

namespace {

constexpr float kTwoPi = 6.2831853f, kPi = 3.14159265f;

// Noise from -1 to 1, the same every time (so a made sound is too)
class Noise {
public:
  explicit Noise(std::uint32_t seed = 0x9E3779B9u) : state_(seed) {}
  float next() {
    state_ ^= state_ << 13;
    state_ ^= state_ >> 17;
    state_ ^= state_ << 5;
    return static_cast<float>(state_) / 2147483648.0f - 1.0f;
  }

private:
  std::uint32_t state_;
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

// A loop of `seconds` from `sample(t)`: made a little longer, with what's
// past the end faded into the start, so the end runs on into the start as
// smoothly as the sound runs on
template <typename Sample>
std::vector<float> makeLoop(std::uint32_t sampleRate, float seconds, Sample sample) {
  constexpr float kBlendSeconds = 0.05f;
  const auto length = static_cast<std::size_t>(seconds * static_cast<float>(sampleRate));
  const std::vector<float> made = make(sampleRate, seconds + kBlendSeconds, sample);
  // (what was made past the loop's end, rounded on its own, may be a sample
  // short of the blend's length: it read past the end)
  const std::size_t blend =
      std::min(static_cast<std::size_t>(kBlendSeconds * static_cast<float>(sampleRate)),
               made.size() > length ? made.size() - length : 0);
  std::vector<float> samples(made.begin(), made.begin() + static_cast<std::ptrdiff_t>(length));
  float peak = 0;
  for (std::size_t i = 0; i < length; ++i) {
    if (i < blend) {
      const float in = static_cast<float>(i) / static_cast<float>(blend);
      samples[i] = in * made[i] + (1 - in) * made[length + i];
    }
    peak = std::max(peak, std::abs(samples[i]));
  }
  for (float &value : samples) {
    value *= 0.9f / peak;
  }
  return samples;
}

} // namespace

std::vector<float> chime(std::uint32_t sampleRate) {
  return make(sampleRate, 0.8f, [](float t) {
    return fadeIn(t, 0.005f) * std::exp(-5.0f * t) *
           (0.6f * std::sin(kTwoPi * 880.0f * t) + 0.25f * std::sin(kTwoPi * 2.76f * 880.0f * t));
  });
}

std::vector<float> knock(std::uint32_t sampleRate) {
  Noise noise;
  float previous = 0;
  return make(sampleRate, 0.3f, [&](float t) {
    // The click: noise with its lows taken out, gone in about 10 ms
    const float hiss = noise.next();
    const float click = (hiss - previous) * 0.5f * std::exp(-t / 0.004f);
    previous = hiss;
    // The body: a low tone and an inharmonic partial, damped fast
    const float body = std::exp(-t / 0.05f) * (0.7f * std::sin(kTwoPi * 160.0f * t) +
                                               0.3f * std::sin(kTwoPi * 430.0f * t));
    return fadeIn(t, 0.001f) * (0.5f * click + body);
  });
}

std::vector<float> blast(std::uint32_t sampleRate) {
  Noise noise;
  float rumble = 0, phase = 0;
  const float rate = static_cast<float>(sampleRate);
  return make(sampleRate, 2.5f, [&](float t) {
    // Noise, low-passed more and more as it dies away (a one-pole filter)
    const float cutoff = 0.02f + 0.3f * std::exp(-t / 0.08f);
    rumble += cutoff * (noise.next() - rumble);
    // A deep thump falling from 90 Hz to 35 Hz
    phase += kTwoPi * (35.0f + 55.0f * std::exp(-t / 0.15f)) / rate;
    const float thump = std::sin(phase) * std::exp(-t / 0.35f);
    return fadeIn(t, 0.002f) * (2.5f * rumble * std::exp(-t / 0.6f) + 0.6f * thump);
  });
}

// The game's small sounds are gentle (the user's: the first ones had an
// edge, then were "a little grating"): no clicks of raw noise, every one
// eased in over a few milliseconds and out to nothing by its end, their
// rings below 2.5 kHz, through two gentle low-passes (makeSoft)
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

// Rises from 0 to 1 over `seconds` along half a cosine: no corner at the
// start or at the top, as a straight ramp has
float easeIn(float t, float seconds) {
  if (t >= seconds) {
    return 1;
  }
  return 0.5f - 0.5f * std::cos(kPi * std::max(0.0f, t) / seconds);
}

// How a soft sound is shaped: through a gentle low-pass at `cutoff` Hz and
// a second at `softer` Hz (the gentler pass: the first alone left an edge),
// eased in over `attack` seconds and out over its last `release`
struct Softened {
  float cutoff, softer, attack, release;
};

// A soft sound: `seconds` of `sample(t)`, softened; peaking at 0.9, as every
// made sound
template <typename Sample>
std::vector<float> makeSoft(std::uint32_t sampleRate, float seconds, const Softened &softened,
                            Sample sample) {
  LowPass lowPass(softened.cutoff, sampleRate), softer(softened.softer, sampleRate);
  return make(sampleRate, seconds, [&](float t) {
    return easeIn(t, softened.attack) * easeIn(seconds - t, softened.release) *
           softer(lowPass(sample(t)));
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

// The same rising along half a cosine
float softRingFrom(float t, float start, float frequency, float decay, float attack) {
  const float into = t - start;
  if (into < 0) {
    return 0;
  }
  return easeIn(into, attack) * std::exp(-into / decay) * std::sin(kTwoPi * frequency * into);
}

// ...and one whose pitch slides from one frequency to another over its first
// `slide` seconds (its phase the frequency's sum, so it never jumps)
float slideFrom(float t, float start, float from, float to, float slide, float decay,
                float attack = 0.005f) {
  const float into = t - start;
  if (into < 0) {
    return 0;
  }
  const float sliding = std::min(into, slide);
  const float phase = from * sliding + (to - from) * sliding * sliding / (2 * slide) +
                      to * std::max(0.0f, into - slide);
  return easeIn(into, attack) * std::exp(-into / decay) * std::sin(kTwoPi * phase);
}

// How loud white noise is made, so that what's left of it under a cutoff
// is as loud at any rate as at 12 kHz, the rate these sounds were first
// tuned at (its power is spread over the whole band, so at a higher rate
// less of it is under the cutoff): a sound made as it loads, at a mixer's
// rate, as it is on a DS
float noiseAtAnyRate(std::uint32_t sampleRate) {
  return std::sqrt(static_cast<float>(sampleRate) / 12000.0f);
}

// Noise with its highs taken out (a one-pole filter at `cutoff` Hz): a
// soft rush or tick in place of a click
class SoftNoise {
public:
  // (`seed`: another noise, for two heard together)
  SoftNoise(float cutoff, std::uint32_t sampleRate, std::uint32_t seed = 0x9E3779B9u)
      : noise_(seed), pull_(1 - std::exp(-kTwoPi * cutoff / static_cast<float>(sampleRate))),
        scale_(noiseAtAnyRate(sampleRate)) {}
  float next() {
    low_ += pull_ * (scale_ * noise_.next() - low_);
    return low_;
  }

private:
  Noise noise_;
  float pull_, scale_, low_ = 0;
};
} // namespace

std::vector<float> tap(std::uint32_t sampleRate) {
  SoftNoise tick(1800, sampleRate);
  return makeSoft(sampleRate, 0.03f,
                  {.cutoff = 2500, .softer = 1400, .attack = 0.003f, .release = 0.008f},
                  [&](float t) {
                    const float ring = std::exp(-t / 0.006f) * std::sin(kTwoPi * 1200.0f * t);
                    return ring + 0.4f * std::exp(-t / 0.003f) * tick.next();
                  });
}

std::vector<float> refusal(std::uint32_t sampleRate) {
  return makeSoft(sampleRate, 0.16f,
                  {.cutoff = 1500, .softer = 900, .attack = 0.012f, .release = 0.02f}, [](float t) {
                    return pulse(t, 0, 0.065f) * hum(t, 196.0f) +
                           pulse(t, 0.08f, 0.07f) * hum(t, 165.0f);
                  });
}

std::vector<float> flick(std::uint32_t sampleRate) {
  // (papery: noise between about 500 Hz and 2 kHz, what passes one filter
  // but not a lower one)
  SoftNoise rush(2000, sampleRate), low(500, sampleRate);
  return makeSoft(
      sampleRate, 0.09f, {.cutoff = 2000, .softer = 1100, .attack = 0.008f, .release = 0.015f},
      [&](float t) { return std::exp(-t / 0.02f) * (rush.next() - 0.6f * low.next()); });
}

std::vector<float> ping(std::uint32_t sampleRate) {
  // C6, then the G6 above it, each a soft bell (with a quiet octave above,
  // dying first)
  const auto bell = [](float t, float start, float frequency) {
    return ringFrom(t, start, frequency, 0.06f, 0.004f) +
           0.08f * ringFrom(t, start, 2 * frequency, 0.025f, 0.004f);
  };
  return makeSoft(sampleRate, 0.3f,
                  {.cutoff = 2500, .softer = 1700, .attack = 0.006f, .release = 0.04f},
                  [&](float t) { return bell(t, 0, 1046.5f) + 0.9f * bell(t, 0.07f, 1568.0f); });
}

std::vector<float> land(std::uint32_t sampleRate) {
  SoftNoise low(190, sampleRate); // (muffled: only the noise's lows)
  return makeSoft(
      sampleRate, 0.06f, {.cutoff = 2000, .softer = 800, .attack = 0.004f, .release = 0.012f},
      [&](float t) {
        return std::exp(-t / 0.012f) * (2.5f * low.next() + 0.6f * std::sin(kTwoPi * 180.0f * t));
      });
}

std::vector<float> place(std::uint32_t sampleRate) {
  SoftNoise tick(2000, sampleRate);
  return makeSoft(sampleRate, 0.14f,
                  {.cutoff = 2500, .softer = 1300, .attack = 0.003f, .release = 0.02f},
                  [&](float t) {
                    // (a hollow body: two low partials, the higher dying
                    // first, and a soft tick as it touches)
                    return 0.5f * std::exp(-t / 0.002f) * tick.next() +
                           ringFrom(t, 0, 420.0f, 0.03f) + 0.35f * ringFrom(t, 0, 1130.0f, 0.012f);
                  });
}

std::vector<float> sweep(std::uint32_t sampleRate) {
  Noise noise;
  float low = 0, band = 0;
  const float rate = static_cast<float>(sampleRate), loudness = noiseAtAnyRate(sampleRate);
  return makeSoft(sampleRate, 0.22f,
                  {.cutoff = 1600, .softer = 1000, .attack = 0.02f, .release = 0.04f},
                  [&](float t) {
                    // (noise through a band rising from 400 Hz to 1.8 kHz,
                    // swelling and gone)
                    const float centre = 400.0f + 1400.0f * t / 0.22f;
                    const float pull = std::min(1.0f, kTwoPi * centre / rate);
                    low += pull * (loudness * noise.next() - low);
                    band += pull * (low - band);
                    const float swell = std::sin(kPi * t / 0.22f);
                    return (low - band) * swell * swell;
                  });
}

std::vector<float> drips(std::uint32_t sampleRate) {
  return makeSoft(sampleRate, 0.62f,
                  {.cutoff = 2500, .softer = 1700, .attack = 0.005f, .release = 0.05f},
                  [](float t) {
                    return slideFrom(t, 0.10f, 520, 900, 0.05f, 0.035f) +
                           0.8f * slideFrom(t, 0.20f, 680, 1150, 0.05f, 0.03f) +
                           0.9f * slideFrom(t, 0.29f, 430, 760, 0.05f, 0.04f) +
                           0.6f * slideFrom(t, 0.42f, 600, 1020, 0.05f, 0.035f);
                  });
}

namespace {
// Samples made at one rate read at another, a straight line between two
// (enough for a soft sound, with little near the top of either's band)
std::vector<float> atRate(const std::vector<float> &samples, std::uint32_t madeAt,
                          std::uint32_t sampleRate) {
  if (madeAt == sampleRate) {
    return samples;
  }
  const double step = static_cast<double>(madeAt) / sampleRate;
  std::vector<float> out(static_cast<std::size_t>(static_cast<double>(samples.size()) / step));
  for (std::size_t i = 0; i < out.size(); ++i) {
    const double at = static_cast<double>(i) * step;
    const std::size_t before = std::min(static_cast<std::size_t>(at), samples.size() - 1);
    const std::size_t after = std::min(before + 1, samples.size() - 1);
    const auto between = static_cast<float>(at - static_cast<double>(before));
    out[i] = samples[before] + between * (samples[after] - samples[before]);
  }
  return out;
}
} // namespace

std::vector<float> flame(std::uint32_t sampleRate) {
  // (its sparks are each a few samples of noise, so how loud each is, and
  // the puff beside them, is chance: made at one rate whichever is asked
  // for, they're the same sparks on every platform)
  constexpr std::uint32_t kMadeAt = 48000;
  SoftNoise rush(1500, kMadeAt), low(260, kMadeAt, 0x12345678u), tick(2600, kMadeAt, 0x2468ACE1u);
  const std::vector<float> made =
      makeSoft(kMadeAt, 0.5f, {.cutoff = 2600, .softer = 1900, .attack = 0.02f, .release = 0.08f},
               [&](float t) {
                 constexpr float kSparks[] = {0.03f, 0.075f, 0.12f, 0.2f, 0.27f, 0.37f};
                 const float grain = tick.next();
                 float sparks = 0;
                 for (const float at : kSparks) {
                   if (t >= at) {
                     sparks += easeIn(t - at, 0.002f) * std::exp(-(t - at) / 0.007f) * grain;
                   }
                 }
                 // (each noise drawn on its own line: within one sum, which
                 // comes first is the compiler's to pick)
                 const float high = rush.next();
                 const float lowBefore = low.next();
                 const float lowAfter = low.next();
                 const float puff = std::exp(-t / 0.11f) * easeIn(t, 0.05f);
                 return puff * (0.7f * (high - lowBefore) + 1.2f * lowAfter) + 1.1f * sparks;
               });
  return atRate(made, kMadeAt, sampleRate);
}

std::vector<float> glass(std::uint32_t sampleRate) {
  const auto ring = [](float t, float start, float frequency) {
    return softRingFrom(t, start, frequency, 0.09f, 0.006f) +
           0.25f * softRingFrom(t, start, 1.51f * frequency, 0.05f, 0.006f);
  };
  return makeSoft(sampleRate, 0.75f,
                  {.cutoff = 3000, .softer = 2200, .attack = 0.006f, .release = 0.1f},
                  [&](float t) {
                    return 0.8f * ring(t, 0.03f, 1318.5f) + ring(t, 0.15f, 1760.0f) +
                           0.8f * ring(t, 0.27f, 1480.0f) + 0.7f * ring(t, 0.39f, 1975.5f);
                  });
}

std::vector<float> plucks(std::uint32_t sampleRate) {
  SoftNoise tick(1600, sampleRate);
  const auto pluck = [](float t, float start, float frequency) {
    return slideFrom(t, start, 0.86f * frequency, frequency, 0.035f, 0.06f, 0.003f) +
           0.22f * softRingFrom(t, start, 3.0f * frequency, 0.012f, 0.002f);
  };
  return makeSoft(sampleRate, 0.5f,
                  {.cutoff = 2500, .softer = 1500, .attack = 0.004f, .release = 0.08f},
                  [&](float t) {
                    return pluck(t, 0.02f, 392.0f) + 0.9f * pluck(t, 0.11f, 493.9f) +
                           0.9f * pluck(t, 0.20f, 587.3f) + 0.03f * tick.next();
                  });
}

std::vector<float> stones(std::uint32_t sampleRate) {
  const auto stone = [](float t, float start, float tune) {
    return softRingFrom(t, start, 620 * tune, 0.012f, 0.002f) +
           0.8f * softRingFrom(t, start, 1070 * tune, 0.008f, 0.002f) +
           0.45f * softRingFrom(t, start, 1730 * tune, 0.005f, 0.0015f) +
           0.5f * softRingFrom(t, start, 210 * tune, 0.018f, 0.003f);
  };
  return makeSoft(sampleRate, 0.62f,
                  {.cutoff = 2600, .softer = 1700, .attack = 0.003f, .release = 0.04f},
                  [&](float t) {
                    return stone(t, 0.01f, 0.8f) + 0.55f * stone(t, 0.27f, 1.1f) +
                           0.45f * stone(t, 0.34f, 0.95f) + 0.4f * stone(t, 0.41f, 1.25f) +
                           0.25f * stone(t, 0.50f, 1.05f);
                  });
}

std::vector<float> runUp(std::uint32_t sampleRate) {
  const auto bell = [](float t, float start, float frequency) {
    return softRingFrom(t, start, frequency, 0.085f, 0.005f) +
           0.12f * softRingFrom(t, start, 2 * frequency, 0.03f, 0.005f);
  };
  return makeSoft(sampleRate, 0.48f,
                  {.cutoff = 2800, .softer = 2000, .attack = 0.005f, .release = 0.08f},
                  [&](float t) {
                    return 0.6f * bell(t, 0, 784.0f) + 0.7f * bell(t, 0.035f, 987.8f) +
                           0.8f * bell(t, 0.07f, 1174.7f) + bell(t, 0.11f, 1568.0f);
                  });
}

// ------------------------------------------------------------------ dice

namespace {
// Plastic dice on a wooden table: the table top's low thump, its body
// (each mode about four of its cycles to die to a third: a knock, where
// the first clack's 2.2 kHz rang for twenty), and the die's own, small
// and quick
constexpr Mode kTableKnock[] = {{200, 0.25f, 0.008f},   {640, 1.0f, 0.006f},
                                {1050, 0.8f, 0.0045f},  {1520, 0.65f, 0.0035f},
                                {2180, 0.45f, 0.0025f}, {2900, 0.25f, 0.0018f}};
// Plastic dice on a felt tray: the felt muffles the table, so the die's
// body rings low and briefly, little above 1 kHz
constexpr Mode kFeltKnock[] = {{170, 0.6f, 0.010f},
                               {380, 1.0f, 0.006f},
                               {700, 0.6f, 0.004f},
                               {1150, 0.35f, 0.0028f},
                               {1700, 0.15f, 0.002f}};
// ...and two plastic dice knocking together, muffled by the hand
constexpr Mode kPlasticTogether[] = {
    {700, 0.5f, 0.004f}, {1150, 1.0f, 0.003f}, {1700, 0.6f, 0.002f}, {2400, 0.3f, 0.0015f}};

// A mode ringing: a two-pole resonator (each sample from its last two,
// turned by the mode's frequency and damped by its decay), as loud as the
// mode says for a push that's over at once
class Resonator {
public:
  Resonator(const Mode &mode, float tune, std::uint32_t sampleRate) {
    const float rate = static_cast<float>(sampleRate);
    const float turn = kTwoPi * mode.frequency * tune / rate;
    const float damp = std::exp(-1 / (mode.decay * rate));
    turn_ = 2 * damp * std::cos(turn);
    damp_ = damp * damp;
    gain_ = mode.loudness * std::sin(turn);
  }
  float operator()(float push) {
    const float out = gain_ * push + turn_ * last_ - damp_ * beforeLast_;
    beforeLast_ = last_;
    last_ = out;
    return out;
  }

private:
  float turn_, damp_, gain_, last_ = 0, beforeLast_ = 0;
};

// A hit, added into `out` from `start` seconds: the two touching for
// `contact` seconds, their push half a sine (a little rough: the surfaces'
// grain), ringing each mode the rate can hold, tuned by `tune`, `loudness`
// times as loud
void strike(std::vector<float> &out, std::uint32_t sampleRate, float start,
            std::span<const Mode> modes, float contact, float loudness, float tune, Noise &grain) {
  const float rate = static_cast<float>(sampleRate);
  std::vector<Resonator> ringing;
  for (const Mode &mode : modes) {
    if (mode.frequency * tune < 0.45f * rate) {
      ringing.emplace_back(mode, tune, sampleRate);
    }
  }
  // (the push's samples add up to `loudness`, at any rate)
  const float push = loudness * kPi / (2 * contact * rate);
  const auto first = static_cast<std::size_t>(start * rate);
  for (std::size_t i = first; i < out.size(); ++i) {
    const float into = (static_cast<float>(i - first) + 0.5f) / rate;
    const float force =
        into < contact ? push * std::sin(kPi * into / contact) * (1 + 0.3f * grain.next()) : 0;
    for (Resonator &mode : ringing) {
      out[i] += mode(force);
    }
  }
}
} // namespace

// (the same plastic dice on each, shaken the same in the hand)
const DiceTable kFeltTray{.knock = kFeltKnock,
                          .softContact = 0.0018f,
                          .hardContact = 0.0008f,
                          .together = kPlasticTogether,
                          .togetherContact = 0.00045f};

const DiceTable kWoodenTable{.knock = kTableKnock,
                             .softContact = 0.0009f,
                             .hardContact = 0.0003f,
                             .together = kPlasticTogether,
                             .togetherContact = 0.00045f};

std::vector<float> dieKnock(std::uint32_t sampleRate, const DiceTable &table, Hit hit) {
  constexpr float kSeconds = 0.04f;
  // (a firm hit's touch between a soft one's and a hard one's)
  const float contact = hit == Hit::Soft   ? table.softContact
                        : hit == Hit::Hard ? table.hardContact
                                           : std::sqrt(table.softContact * table.hardContact);
  Noise grain;
  std::vector<float> struck(static_cast<std::size_t>(kSeconds * static_cast<float>(sampleRate)));
  strike(struck, sampleRate, 0, table.knock, contact, 1, 1, grain);
  std::size_t next = 0;
  return makeSoft(sampleRate, kSeconds,
                  {.cutoff = 3200, .softer = 4500, .attack = 0.002f, .release = 0.01f},
                  [&](float) { return struck[next++]; });
}

std::vector<float> diceShaken(std::uint32_t sampleRate, const DiceTable &table) {
  constexpr float kSeconds = 0.13f;
  // (the knocks: when, how loud, and each tuned a little differently, as
  // the dice meet at another corner or face each time)
  struct Knock {
    float at, loudness, tune;
  };
  constexpr Knock kKnocks[] = {
      {0.004f, 0.5f, 1.0f},  {0.017f, 0.9f, 0.93f},  {0.029f, 0.4f, 1.06f}, {0.038f, 0.7f, 0.97f},
      {0.052f, 1.0f, 1.03f}, {0.063f, 0.45f, 0.95f}, {0.077f, 0.8f, 1.08f}, {0.088f, 0.55f, 0.99f},
      {0.101f, 0.7f, 0.94f}, {0.112f, 0.4f, 1.04f}};
  Noise grain;
  std::vector<float> shaken(static_cast<std::size_t>(kSeconds * static_cast<float>(sampleRate)));
  for (const Knock &knock : kKnocks) {
    strike(shaken, sampleRate, knock.at, table.together, table.togetherContact, knock.loudness,
           knock.tune, grain);
  }
  // (and the hand: a soft, low rush, swelling and gone)
  SoftNoise rush(450, sampleRate);
  std::size_t next = 0;
  return makeSoft(sampleRate, kSeconds,
                  {.cutoff = 2200, .softer = 3000, .attack = 0.003f, .release = 0.02f},
                  [&](float t) {
                    const float swell = std::sin(kPi * t / kSeconds);
                    return shaken[next++] + 1.2f * rush.next() * swell * swell;
                  });
}

std::vector<float> rattle(std::uint32_t sampleRate) { return diceShaken(sampleRate, kFeltTray); }

std::vector<float> clack(std::uint32_t sampleRate) {
  return dieKnock(sampleRate, kFeltTray, Hit::Firm);
}

std::vector<float> softClack(std::uint32_t sampleRate) {
  return dieKnock(sampleRate, kFeltTray, Hit::Soft);
}

std::vector<float> hardClack(std::uint32_t sampleRate) {
  return dieKnock(sampleRate, kFeltTray, Hit::Hard);
}

std::vector<float> note(std::uint32_t sampleRate) {
  // (its overtone, two octaves up, bright at the attack and gone in about
  // a tenth of a second: the note rings round; and it fades out over its
  // last tenth, so it never stops with a click)
  const float frequency = 440.0f * std::pow(2.0f, static_cast<float>(kNoteKey - 69) / 12.0f);
  constexpr float kSeconds = 1.5f;
  return make(sampleRate, kSeconds, [=](float t) {
    const float phase = kTwoPi * frequency * t;
    return fadeIn(t, 0.005f) * fadeOut(t, kSeconds, 0.1f) * std::exp(-2.5f * t) *
           (std::sin(phase) + 0.15f * std::exp(-t / 0.1f) * std::sin(4 * phase));
  });
}

std::vector<float> shot(std::uint32_t sampleRate) {
  Noise noise;
  float body = 0;
  return make(sampleRate, 0.4f, [&](float t) {
    // The crack: bright noise, gone in about 15 ms
    const float crack = noise.next() * std::exp(-t / 0.006f);
    // The thump: the same noise low-passed, and a 70 Hz tone, dying slower
    body += 0.08f * (noise.next() - body);
    const float thump = std::exp(-t / 0.07f) * (2.0f * body + 0.5f * std::sin(kTwoPi * 70.0f * t));
    return fadeIn(t, 0.0005f) * (crack + thump);
  });
}

std::vector<float> zap(std::uint32_t sampleRate) {
  float phase = 0;
  const float rate = static_cast<float>(sampleRate);
  return make(sampleRate, 0.3f, [&](float t) {
    phase += kTwoPi * (200.0f + 1400.0f * std::exp(-t / 0.06f)) / rate;
    // A sine and its odd harmonics: a buzz, softer than a square wave
    const float buzz = std::sin(phase) + 0.3f * std::sin(3 * phase) + 0.15f * std::sin(5 * phase);
    return fadeIn(t, 0.002f) * std::exp(-t / 0.08f) * buzz;
  });
}

std::vector<float> whoosh(std::uint32_t sampleRate) {
  Noise noise;
  float low = 0, band = 0;
  return make(sampleRate, 0.8f, [&](float t) {
    // Noise through a filter whose band rises with the swell (two one-pole
    // filters: what passes the first but not the second)
    const float cutoff = 0.02f + 0.15f * t / 0.8f;
    low += cutoff * (noise.next() - low);
    band += 0.5f * cutoff * (low - band);
    const float swell = std::sin(3.1415927f * t / 0.8f);
    return swell * swell * (low - band);
  });
}

std::vector<float> crackle(std::uint32_t sampleRate) {
  Noise noise;
  float pop = 0;
  const float rate = static_cast<float>(sampleRate);
  return make(sampleRate, 1.2f, [&](float t) {
    // A pop starts at random, more often early on, and dies in 3 ms
    const float chance = 600.0f * std::exp(-t / 0.4f) / rate;
    if ((noise.next() + 1) * 0.5f < chance) {
      pop = 0.5f + 0.5f * std::abs(noise.next());
    }
    pop *= std::exp(-1.0f / (0.003f * rate));
    // Fades out over the last 0.2 s
    const float end = std::min(1.0f, (1.2f - t) / 0.2f);
    return fadeIn(t, 0.002f) * end * pop * noise.next();
  });
}

std::vector<float> engine(std::uint32_t sampleRate) {
  Noise noise;
  float rumble = 0;
  return makeLoop(sampleRate, 1.0f, [&](float t) {
    const float phase = kTwoPi * 50.0f * t;
    const float hum = std::sin(phase) + 0.6f * std::sin(2 * phase) + 0.4f * std::sin(3 * phase) +
                      0.2f * std::sin(5 * phase);
    rumble += 0.05f * (noise.next() - rumble);
    // Each turn of the engine pulses (a 25 Hz throb)
    const float throb = 0.75f + 0.25f * std::sin(kTwoPi * 25.0f * t);
    return throb * (hum + 3.0f * rumble);
  });
}

std::vector<float> wind(std::uint32_t sampleRate) {
  Noise noise;
  float low = 0, band = 0;
  return makeLoop(sampleRate, 2.0f, [&](float t) {
    // A gust once a loop: louder and higher
    const float gust = 0.5f - 0.5f * std::cos(kTwoPi * t / 2.0f);
    const float cutoff = 0.01f + 0.03f * gust;
    low += cutoff * (noise.next() - low);
    band += 0.3f * cutoff * (low - band);
    return (0.4f + 0.6f * gust) * (low - band);
  });
}

std::vector<float> made(std::string_view name, std::uint32_t sampleRate) {
  using Recipe = std::vector<float> (*)(std::uint32_t);
  static constexpr std::pair<std::string_view, Recipe> kRecipes[] = {
      {"chime", chime},         {"knock", knock},         {"blast", blast},
      {"note", note},           {"shot", shot},           {"zap", zap},
      {"whoosh", whoosh},       {"crackle", crackle},     {"tap", tap},
      {"refusal", refusal},     {"rattle", rattle},       {"clack", clack},
      {"softClack", softClack}, {"hardClack", hardClack}, {"flick", flick},
      {"ping", ping},           {"land", land},           {"place", place},
      {"sweep", sweep},         {"drips", drips},         {"flame", flame},
      {"glass", glass},         {"plucks", plucks},       {"stones", stones},
      {"runUp", runUp},         {"engine", engine},       {"wind", wind}};
  for (const auto &[named, recipe] : kRecipes) {
    if (named == name) {
      return recipe(sampleRate);
    }
  }
  return {};
}

} // namespace ScratchPadd::Audio::MadeSounds
