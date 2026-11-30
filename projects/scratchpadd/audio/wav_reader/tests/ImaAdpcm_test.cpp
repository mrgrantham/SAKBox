// IMA-ADPCM in the DS's layout: the header, whole words, the frames it
// holds, and samples decoded close to the original from the first
#include <ScratchPadd/Audio/ImaAdpcm.hpp>

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>

using namespace ScratchPadd::Audio;

namespace {

// A tone at 440 Hz, sampled at 12000 a second, starting at its loudest
std::vector<std::int16_t> tone(std::size_t frames) {
  std::vector<std::int16_t> samples(frames);
  for (std::size_t i = 0; i < frames; ++i)
    samples[i] = static_cast<std::int16_t>(20000 * std::cos(2 * M_PI * 440 * i / 12000.0));
  return samples;
}

} // namespace

TEST(ImaAdpcmTest, TheDsLayoutIsAHeaderThenWholeWords) {
  const std::vector<std::int16_t> samples = tone(101);
  const std::vector<std::uint8_t> packed = ImaAdpcm::forDs(samples);
  EXPECT_EQ(packed.size() % 4, 0u);
  // (the first sample, little-endian, then the first step's index)
  EXPECT_EQ(static_cast<std::int16_t>(packed[0] | (packed[1] << 8)), samples[0]);
  EXPECT_LE(packed[2], 88);
  EXPECT_EQ(packed[3], 0);
  // (a quarter of 16-bit's size, give or take the header and padding)
  EXPECT_LE(packed.size(), ImaAdpcm::kDsHeaderBytes + samples.size() / 2 + 4);
  EXPECT_GE(ImaAdpcm::dsFrames(packed.size()), samples.size());
  EXPECT_EQ(ImaAdpcm::fromDs(packed).size(), ImaAdpcm::dsFrames(packed.size()));
}

TEST(ImaAdpcmTest, DecodesCloseToTheOriginalFromTheFirstSample) {
  const std::vector<std::int16_t> samples = tone(1200);
  const std::vector<std::int16_t> heard = ImaAdpcm::fromDs(ImaAdpcm::forDs(samples));
  ASSERT_GE(heard.size(), samples.size());
  double worstEarly = 0, squares = 0;
  for (std::size_t i = 0; i < samples.size(); ++i) {
    const double error = std::abs(heard[i] - samples[i]);
    if (i < 16)
      worstEarly = std::max(worstEarly, error);
    squares += error * error;
  }
  // (the starting step suits the sound: no ramp up while the steps grow)
  EXPECT_LT(worstEarly, 3000);
  EXPECT_LT(std::sqrt(squares / samples.size()), 400); // (of a tone at 20000)
}

TEST(ImaAdpcmTest, TheStartingStepSuitsTheFirstChange) {
  EXPECT_EQ(ImaAdpcm::startingIndex(std::vector<std::int16_t>{0, 0}), 0);
  const std::vector<std::int16_t> jump{0, 10000};
  EXPECT_GT(ImaAdpcm::startingIndex(jump), 60);
}

TEST(ImaAdpcmTest, NothingIsNothing) {
  EXPECT_TRUE(ImaAdpcm::forDs({}).empty());
  EXPECT_TRUE(ImaAdpcm::fromDs({}).empty());
  EXPECT_EQ(ImaAdpcm::dsFrames(0), 0u);
}
