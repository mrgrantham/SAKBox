// A person's WAV file read (every kind of sample, any channels), what's wrong
// with one said, none of its sizes trusted, and a recording made ready for a
// game: at another rate the same sound, what the rate can't hold gone, its
// ends faded, never past full scale
#include "SoundTestFiles.hpp"

#include <ScratchPadd/Audio/SoundFiles/Recording.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <string>
#include <vector>

using namespace ScratchPadd::Audio::SoundFiles;
using SoundTestFiles::Bytes;
using SoundTestFiles::strengthAt;
using SoundTestFiles::tone;
using SoundTestFiles::Wav;

namespace {

constexpr double kMostSeconds = 2;

Recording readOk(const Bytes &file) {
  std::string problem;
  const auto recording = readWav(file, kMostSeconds, problem);
  EXPECT_TRUE(recording) << problem;
  return recording.value_or(Recording{});
}

std::string problemOf(const Bytes &file) {
  std::string problem;
  EXPECT_FALSE(readWav(file, kMostSeconds, problem));
  EXPECT_FALSE(problem.empty());
  return problem;
}

// `problem` says `words`
void expectSays(const std::string &problem, const std::string &words) {
  EXPECT_NE(problem.find(words), std::string::npos) << problem;
}

} // namespace

TEST(RecordingTest, EveryKindOfSampleReadsTheSame) {
  const std::vector<double> samples = tone(440, 0.05, 48000);
  struct Kind {
    int bits;
    bool floating;
  };
  for (const Kind kind :
       {Kind{8, false}, {16, false}, {24, false}, {32, false}, {32, true}, {64, true}})
    for (const bool extensible : {false, true}) {
      const Recording read = readOk(Wav{.samples = samples,
                                        .bits = kind.bits,
                                        .floating = kind.floating,
                                        .extensible = extensible}
                                        .bytes());
      ASSERT_EQ(read.samples.size(), samples.size()) << kind.bits;
      EXPECT_EQ(read.rate, 48000u);
      for (std::size_t i = 0; i < samples.size(); ++i)
        ASSERT_NEAR(read.samples[i], samples[i], kind.bits == 8 ? 0.02 : 0.0001) << kind.bits;
    }
}

TEST(RecordingTest, ItsChannelsAreAveraged) {
  for (const int channels : {2, 6, 40}) {
    Wav wav{.channels = channels};
    for (int frame = 0; frame < 100; ++frame)
      for (int channel = 0; channel < channels; ++channel)
        wav.samples.push_back(channel == 0 ? 0.5 : 0); // (the first only)
    const Recording read = readOk(wav.bytes());
    ASSERT_EQ(read.samples.size(), 100u);
    EXPECT_NEAR(read.samples[50], 0.5 / channels, 0.0001);
  }
}

TEST(RecordingTest, OddRatesAreReadAndAbsurdOnesAreNot) {
  for (const std::uint32_t rate : {1000u, 8000u, 11025u, 44100u, 96000u, 192000u})
    EXPECT_EQ(readOk(Wav{.samples = tone(100, 0.1, rate), .rate = rate}.bytes()).rate, rate);
  for (const std::uint32_t rate : {0u, 5u, 999u, 400001u, 0xFFFFFFFFu})
    expectSays(problemOf(Wav{.samples = tone(100, 0.01, 48000), .saysRate = rate}.bytes()),
               "samples a second");
}

TEST(RecordingTest, WhatsWrongIsSaid) {
  const std::vector<double> samples = tone(440, 0.05, 48000);
  expectSays(problemOf({}), "isn't a WAV file");
  expectSays(problemOf({1, 2, 3, 4}), "isn't a WAV file");
  const auto named = [](std::string_view start) {
    Bytes file(start.begin(), start.end());
    file.resize(100);
    return file;
  };
  expectSays(problemOf(named("ID3")), "is an MP3 file, whatever its name says");
  expectSays(problemOf(named(std::string_view("\0\0\0 ftypM4A", 11))), "is an M4A file");
  expectSays(problemOf(named("FORM....AIFF")), "is an AIFF file");
  expectSays(problemOf(Wav{.samples = {}}.bytes()), "holds no sound");
  expectSays(problemOf(Wav{.samples = tone(440, 2.5, 48000)}.bytes()),
             "is 2.5 s long, and a sound can be 2.0 s at most");
  // (a little over never reads as if it weren't)
  expectSays(problemOf(Wav{.samples = tone(440, 2.04, 48000)}.bytes()),
             "is 2.1 s long, and a sound can be 2.0 s at most");
  expectSays(problemOf(Wav{.samples = samples, .saysFormat = 85}.bytes()), "format 85");
  expectSays(problemOf(Wav{.samples = samples, .saysChannels = 0}.bytes()), "no channels");
  expectSays(problemOf(Wav{.samples = samples, .saysChannels = 60000}.bytes()), "contradicts");
  expectSays(problemOf(Wav{.samples = samples, .saysFrameBytes = 3}.bytes()), "contradicts");
  expectSays(problemOf(Wav{.samples = samples, .saysFrameBytes = 0}.bytes()), "contradicts");
  for (const double bad : {std::nan(""), std::numeric_limits<double>::infinity()})
    expectSays(problemOf(Wav{.samples = {0, bad, 0}, .bits = 64, .floating = true}.bytes()),
               "aren't numbers");
  // (numbers, but none that a sound has: a filter's sums went past a float's)
  for (const double bad : {2e38, -2e38, 1e300})
    expectSays(problemOf(Wav{.samples = {0, bad, 0}, .bits = 64, .floating = true}.bytes()),
               "far louder than any sound");
  // ...where some programs' floats go as high as their whole numbers would
  const Recording high =
      readOk(Wav{.samples = tone(440, 0.05, 48000, 0x1p31), .bits = 32, .floating = true}.bytes());
  const std::vector<std::int16_t> ready = madeReady(high, 12000);
  const std::vector<std::int16_t> middle(ready.begin() + 60, ready.end() - 60); // (not its fades)
  EXPECT_NEAR(strengthAt(440, middle, 12000, 32767), 1, 0.05);
}

// A length past the file's end is a file cut short; the ones programs write
// before they know it aren't
TEST(RecordingTest, LengthsThatLie) {
  const std::vector<double> samples = tone(440, 0.05, 48000);
  const auto length = static_cast<std::uint32_t>(2 * samples.size());
  for (const std::uint32_t says : {length + 1, length + 2, 0x10000000u})
    expectSays(problemOf(Wav{.samples = samples, .saysBytes = says}.bytes()), "was cut short");
  for (const std::uint32_t says : {0x7FFFF000u, 0xFFFFFFFFu})
    EXPECT_EQ(readOk(Wav{.samples = samples, .saysBytes = says}.bytes()).samples.size(),
              samples.size());
  EXPECT_EQ(readOk(Wav{.samples = samples, .saysBytes = 20}.bytes()).samples.size(), 10u);
}

// A chunk before the samples (a program's name, a date) is passed over, with
// the byte that pads one of an odd length, which that length doesn't count
TEST(RecordingTest, AChunkBeforeTheSamples) {
  const std::vector<double> samples = tone(440, 0.05, 48000);
  for (const Bytes &before : {Bytes{1}, Bytes{1, 2}, Bytes{1, 2, 3}}) {
    const Recording read = readOk(Wav{.samples = samples, .before = before}.bytes());
    ASSERT_EQ(read.samples.size(), samples.size()) << before.size();
    EXPECT_NEAR(read.samples[100], samples[100], 0.0001);
  }
}

// Cut at each byte, and each byte of its header changed: read or refused with
// a reason, nothing past its end touched (--config=asan-ubsan says if so)
TEST(RecordingTest, CutAndCorruptFiles) {
  for (const bool extensible : {false, true}) {
    const Bytes whole =
        Wav{.samples = tone(440, 0.002, 48000), .channels = 2, .bits = 24, .extensible = extensible}
            .bytes();
    const auto tried = [](const Bytes &file) {
      std::string problem;
      const auto read = readWav(file, kMostSeconds, problem);
      EXPECT_EQ(read.has_value(), problem.empty());
      if (read) {
        EXPECT_LE(read->samples.size(), file.size());
      }
    };
    for (std::size_t size = 0; size < whole.size(); ++size)
      tried(Bytes(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(size)));
    for (std::size_t at = 0; at < 80; ++at)
      for (int value = 0; value < 256; ++value) {
        Bytes changed = whole;
        changed[at] = static_cast<std::uint8_t>(value);
        tried(changed);
      }
  }
}

// At another rate, as long and as high as it was
TEST(RecordingTest, AnotherRateIsTheSameSound) {
  for (const std::uint32_t from : {8000u, 22050u, 44100u, 48000u, 96000u})
    for (const std::uint32_t to : {8000u, 12000u, 32728u, 48000u}) {
      const std::vector<double> made = tone(1000, 0.25, from);
      const std::vector<float> samples(made.begin(), made.end());
      const std::vector<float> heard = resampled(samples, from, to);
      EXPECT_NEAR(static_cast<double>(heard.size()) / to,
                  static_cast<double>(samples.size()) / from, 1.0 / to)
          << from << " to " << to;
      // (away from its ends, where the filter reaches past it)
      const std::vector<float> middle(heard.begin() + to / 20, heard.end() - to / 20);
      EXPECT_NEAR(strengthAt(1000, middle, to), 0.5, 0.01) << from << " to " << to;
    }
}

// What the lower rate can't hold is gone, not folded back as another note:
// 9 kHz at 12,000 a second would be heard at 3 kHz
TEST(RecordingTest, NothingFoldsBack) {
  const std::vector<double> made = tone(9000, 0.25, 48000);
  const std::vector<float> heard =
      resampled(std::vector<float>(made.begin(), made.end()), 48000, 12000);
  const std::vector<float> middle(heard.begin() + 600, heard.end() - 600);
  for (const float sample : middle)
    ASSERT_LT(std::abs(sample), 0.001);
}

TEST(RecordingTest, MadeReadyFadesAndFits) {
  // (loud from its very start to its very end, as one cut from the middle of
  // another, and at its loudest past full scale)
  const Recording recording{.samples = std::vector<float>(4800, 1.5f), .rate = 48000};
  const std::vector<std::int16_t> ready = madeReady(recording, 48000);
  ASSERT_EQ(ready.size(), 4800u);
  EXPECT_EQ(ready.front(), 0);
  EXPECT_TRUE(std::is_sorted(ready.begin(), ready.begin() + 48));
  EXPECT_EQ(ready[48], 32767);   // (its first 1 ms only)
  EXPECT_EQ(ready[4500], 32767); // (its last 5 ms only)
  EXPECT_EQ(ready.back(), 0);
  EXPECT_TRUE(std::is_sorted(ready.rbegin(), ready.rbegin() + 240));
  // A quiet one stays as quiet
  const Recording quiet{.samples = std::vector<float>(4800, 0.1f), .rate = 48000};
  EXPECT_EQ(madeReady(quiet, 48000)[2400], 3277);
  // ...and the shortest there can be is still one
  EXPECT_EQ(madeReady({.samples = {0.5f}, .rate = 48000}, 12000).size(), 1u);
}
