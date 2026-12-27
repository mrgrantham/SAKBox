#include <ScratchPadd/Audio/SoundFiles/Recording.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <numbers>
#include <string_view>

namespace ScratchPadd::Audio::SoundFiles {

namespace {

constexpr std::uint16_t kPcm = 1, kFloat = 3, kExtensible = 0xFFFE;
constexpr std::uint32_t kLowestRate = 1000, kHighestRate = 400000;
// Full scale is 1, but some programs write floats as high as whole numbers
// of 32 bits go (2^31); nothing means more than this, and a sum of samples
// near a float's end would go past it
constexpr double kLoudest = 1e10;
// A length written before the end was known (a program writing to a pipe):
// the samples are whatever follows
constexpr std::uint32_t kLengthNotKnown = 0x7FFFF000;

std::uint64_t littleEndian(const std::uint8_t *p, int bytes) {
  std::uint64_t value = 0;
  for (int i = 0; i < bytes; ++i)
    value |= static_cast<std::uint64_t>(p[i]) << (8 * i);
  return value;
}
std::uint16_t u16(const std::uint8_t *p) { return static_cast<std::uint16_t>(littleEndian(p, 2)); }
std::uint32_t u32(const std::uint8_t *p) { return static_cast<std::uint32_t>(littleEndian(p, 4)); }

bool startsWith(std::span<const std::uint8_t> file, std::size_t at, std::string_view word) {
  return file.size() >= at + word.size() &&
         std::memcmp(file.data() + at, word.data(), word.size()) == 0;
}

// What a file that isn't a WAV is, where that's easy to tell
std::string_view kindOf(std::span<const std::uint8_t> file) {
  if (startsWith(file, 0, "ID3") ||
      (file.size() > 1 && file[0] == 0xFF && (file[1] & 0xE0) == 0xE0))
    return "an MP3";
  if (startsWith(file, 0, "FORM"))
    return "an AIFF";
  if (startsWith(file, 0, "fLaC"))
    return "a FLAC";
  if (startsWith(file, 0, "OggS"))
    return "an Ogg";
  if (startsWith(file, 4, "ftyp"))
    return "an M4A";
  if (startsWith(file, 0, "MThd"))
    return "a MIDI";
  return {};
}

struct Format {
  std::uint16_t tag = 0, channels = 0, frameBytes = 0, bits = 0;
  std::uint32_t rate = 0;
  int sampleBytes() const { return bits / 8; }
};

// The "fmt " chunk's `body` (16 bytes at least)
Format formatOf(std::span<const std::uint8_t> body) {
  Format format{.tag = u16(body.data()),
                .channels = u16(body.data() + 2),
                .frameBytes = u16(body.data() + 12),
                .bits = u16(body.data() + 14),
                .rate = u32(body.data() + 4)};
  // (the long form, for 24 bits or many channels: the real tag starts a GUID)
  if (format.tag == kExtensible && body.size() >= 40)
    format.tag = u16(body.data() + 24);
  return format;
}

std::string problemWith(const Format &format) {
  const bool whole = format.tag == kPcm && (format.bits == 8 || format.bits == 16 ||
                                            format.bits == 24 || format.bits == 32);
  const bool floating = format.tag == kFloat && (format.bits == 32 || format.bits == 64);
  if (!whole && !floating)
    return "holds its samples in a way that can't be read here (format " +
           std::to_string(format.tag) + ", " + std::to_string(format.bits) +
           " bits): save it as a 16-bit PCM WAV";
  if (format.channels == 0)
    return "says it has no channels: save it again";
  if (format.rate < kLowestRate || format.rate > kHighestRate)
    return "says it has " + std::to_string(format.rate) +
           " samples a second, which no sound has: save it again, at 48,000";
  if (format.frameBytes != format.channels * format.sampleBytes())
    return "contradicts itself on how its samples are laid out: save it again";
  return {};
}

double sampleAt(const std::uint8_t *p, const Format &format) {
  const int bytes = format.sampleBytes();
  const std::uint64_t raw = littleEndian(p, bytes);
  if (format.tag == kFloat)
    return bytes == 4 ? static_cast<double>(std::bit_cast<float>(static_cast<std::uint32_t>(raw)))
                      : std::bit_cast<double>(raw);
  if (bytes == 1) // (8 bits: around 128, not signed)
    return (static_cast<double>(raw) - 128) / 128;
  // (its top bit made a 64-bit number's, so the sign comes with it)
  const auto shifted = static_cast<std::int64_t>(raw << (64 - 8 * bytes));
  return static_cast<double>(shifted) / 9223372036854775808.0; // (2^63)
}

// (a part of a tenth counts as one, so that what's over a limit reads as over)
std::string inTenths(double value) {
  char text[32];
  std::snprintf(text, sizeof text, "%.1f", std::ceil(value * 10) / 10);
  return text;
}

} // namespace

std::optional<Recording> readWav(std::span<const std::uint8_t> file, double mostSeconds,
                                 std::string &problem) {
  if (!startsWith(file, 0, "RIFF") || !startsWith(file, 8, "WAVE")) {
    const std::string_view kind = kindOf(file);
    problem = kind.empty() ? "isn't a WAV file"
                           : "is " + std::string(kind) + " file, whatever its name says";
    problem += ": make a WAV of it (the README says how)";
    return std::nullopt;
  }
  std::optional<Format> format;
  std::span<const std::uint8_t> data;
  bool found = false;
  // The chunks, each its name, its length and its bytes ("fmt " says what the
  // samples are, "data" holds them); a length is only believed as far as the
  // file goes
  for (std::uint64_t at = 12; !found && at + 8 <= file.size();) {
    const std::uint32_t length = u32(file.data() + at + 4);
    const std::span<const std::uint8_t> rest = file.subspan(static_cast<std::size_t>(at) + 8);
    if (startsWith(file, static_cast<std::size_t>(at), "fmt ") && length >= 16 &&
        rest.size() >= length) {
      format = formatOf(rest.first(length));
    } else if (startsWith(file, static_cast<std::size_t>(at), "data")) {
      if (length > rest.size() && length < kLengthNotKnown) {
        problem = "was cut short: it says it holds " + std::to_string(length) +
                  " bytes of sound, and has " + std::to_string(rest.size()) +
                  ". Save or copy it again";
        return std::nullopt;
      }
      data = rest.first(std::min<std::size_t>(length, rest.size()));
      found = true;
    }
    at += 8 + static_cast<std::uint64_t>(length) + (length & 1); // (padded to an even length)
  }
  if (!format) {
    problem = "doesn't say what its samples are: save it again";
    return std::nullopt;
  }
  if (problem = problemWith(*format); !problem.empty())
    return std::nullopt;
  const std::size_t frames = data.size() / format->frameBytes;
  if (frames == 0) {
    problem = "holds no sound";
    return std::nullopt;
  }
  const double seconds = static_cast<double>(frames) / format->rate;
  if (seconds > mostSeconds) {
    problem = "is " + inTenths(seconds) + " s long, and a sound can be " + inTenths(mostSeconds) +
              " s at most: cut it shorter";
    return std::nullopt;
  }
  Recording recording{.rate = format->rate};
  recording.samples.reserve(frames);
  for (std::size_t frame = 0; frame < frames; ++frame) {
    double sum = 0;
    for (std::size_t channel = 0; channel < format->channels; ++channel)
      sum += sampleAt(data.data() + frame * format->frameBytes +
                          channel * static_cast<std::size_t>(format->sampleBytes()),
                      *format);
    const double sample = sum / format->channels;
    if (!(std::abs(sample) <= kLoudest)) {
      problem = std::isfinite(sample) ? "has samples far louder than any sound's, so it's damaged"
                                      : "has samples that aren't numbers";
      problem += ": save it again as a 16-bit PCM WAV";
      return std::nullopt;
    }
    recording.samples.push_back(static_cast<float>(sample));
  }
  return recording;
}

std::vector<float> resampled(std::span<const float> samples, std::uint32_t from, std::uint32_t to) {
  if (samples.empty() || from == to || from == 0 || to == 0)
    return {samples.begin(), samples.end()};
  constexpr double kPi = std::numbers::pi;
  // The highest frequency kept, in cycles a sample of `samples`: a little
  // under half the lower rate, so the filter has closed by there
  const double cutoff = 0.46 * std::min(1.0, static_cast<double>(to) / from);
  const double reach = 32 / (2 * cutoff); // (samples each side: 32 of the filter's turns)
  const auto last = static_cast<std::int64_t>(samples.size()) - 1;
  const auto frames =
      static_cast<std::size_t>((static_cast<std::uint64_t>(samples.size()) * to + from / 2) / from);
  std::vector<float> out(std::max<std::size_t>(1, frames));
  for (std::size_t n = 0; n < out.size(); ++n) {
    const double centre = static_cast<double>(n) * from / to;
    double sum = 0;
    const auto first = static_cast<std::int64_t>(std::ceil(centre - reach));
    const auto end = static_cast<std::int64_t>(std::floor(centre + reach));
    for (std::int64_t k = std::max<std::int64_t>(0, first); k <= std::min(last, end); ++k) {
      const double x = static_cast<double>(k) - centre;
      const double turn = 2 * kPi * cutoff * x;
      const double sinc = std::abs(turn) < 1e-9 ? 1 : std::sin(turn) / turn;
      const double window = // (Blackman's: what's folded back is 74 dB down)
          0.42 + 0.5 * std::cos(kPi * x / reach) + 0.08 * std::cos(2 * kPi * x / reach);
      sum += samples[static_cast<std::size_t>(k)] * 2 * cutoff * sinc * window;
    }
    out[n] = static_cast<float>(sum);
  }
  return out;
}

std::vector<std::int16_t> madeReady(const Recording &recording, std::uint32_t rate) {
  std::vector<float> samples = resampled(recording.samples, recording.rate, rate);
  // (the fades: 1 ms in, which leaves a knock its edge, and 5 out, but no more
  // than a tenth of a short one)
  const std::size_t in = std::min<std::size_t>(rate / 1000, samples.size() / 10);
  const std::size_t out = std::min<std::size_t>(rate / 200, samples.size() / 10);
  const auto risen = [](std::size_t i, std::size_t of) {
    return static_cast<float>(
        0.5 - 0.5 * std::cos(std::numbers::pi * static_cast<double>(i) / static_cast<double>(of)));
  };
  for (std::size_t i = 0; i < in; ++i)
    samples[i] *= risen(i, in);
  for (std::size_t i = 0; i < out; ++i)
    samples[samples.size() - 1 - i] *= risen(i, out);
  float peak = 1;
  for (const float sample : samples)
    peak = std::max(peak, std::abs(sample));
  std::vector<std::int16_t> ready;
  ready.reserve(samples.size());
  for (const float sample : samples)
    ready.push_back(static_cast<std::int16_t>(std::lround(sample / peak * 32767)));
  return ready;
}

} // namespace ScratchPadd::Audio::SoundFiles
