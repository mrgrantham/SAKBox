// The integer WAV reader (the DS's), on files it writes and on edge cases
#include <ScratchPadd/Audio/WavReader.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

using namespace ScratchPadd::Audio;

namespace {

Wav::Sound readBack(const std::vector<std::uint8_t> &bytes) {
  Wav::Sound sound;
  std::string error;
  EXPECT_TRUE(Wav::read(bytes.data(), bytes.size(), sound, error)) << error;
  return sound;
}

// A 440 Hz sine, half full scale, `frames` long at 16 kHz
std::vector<std::int16_t> sine(std::size_t frames) {
  std::vector<std::int16_t> samples(frames);
  for (std::size_t i = 0; i < frames; ++i) {
    samples[i] = static_cast<std::int16_t>(16000 * std::sin(6.2831853 * 440 * i / 16000.0));
  }
  return samples;
}

} // namespace

TEST(WavReaderTest, SixteenBitAsWritten) {
  const std::vector<std::int16_t> stereo = {0, 1, -1, 32767, -32768, 1234};
  const Wav::Sound sound = readBack(Wav::write16(stereo, 22050, 2));
  EXPECT_EQ(sound.rate, 22050u);
  EXPECT_EQ(sound.channels, 2);
  EXPECT_EQ(sound.bits, 16);
  EXPECT_EQ(sound.samples16, stereo);
  EXPECT_EQ(sound.frames(), 3u);
}

// 8-bit WAV samples are unsigned; they come back signed, as the DS plays them
TEST(WavReaderTest, EightBitAsWritten) {
  const std::vector<std::int8_t> mono = {0, 1, -1, 127, -128};
  const Wav::Sound sound = readBack(Wav::write8(mono, 8000, 1));
  EXPECT_EQ(sound.bits, 8);
  EXPECT_EQ(sound.samples8, mono);
}

// IMA-ADPCM decodes close to what was encoded (it keeps 4 bits a sample),
// whole blocks of it
TEST(WavReaderTest, ImaAdpcmDecodesCloseToTheOriginal) {
  const std::vector<std::int16_t> original = sine(2000);
  const auto bytes = Wav::writeImaAdpcm(original, 16000);
  EXPECT_LT(bytes.size(), original.size() * 2 / 3); // smaller than 16-bit by far
  const Wav::Sound sound = readBack(bytes);
  EXPECT_EQ(sound.bits, 16);
  ASSERT_GE(sound.samples16.size(), original.size()); // (padded to whole blocks)
  double error = 0;
  for (std::size_t i = 0; i < original.size(); ++i) {
    error += std::abs(sound.samples16[i] - original[i]);
  }
  EXPECT_LT(error / original.size(), 300); // about 2% of the signal
}

// Chunks it doesn't know (here a "LIST" before the samples) are skipped
TEST(WavReaderTest, SkipsOtherChunks) {
  auto bytes = Wav::write16({1, 2, 3}, 8000, 1);
  const std::vector<std::uint8_t> list = {'L', 'I', 'S', 'T', 3, 0, 0, 0, 'a', 'b', 'c', 0};
  const auto data =
      std::search(bytes.begin(), bytes.end(), std::begin("data"), std::end("data") - 1);
  bytes.insert(data, list.begin(), list.end());
  EXPECT_EQ(readBack(bytes).samples16, (std::vector<std::int16_t>{1, 2, 3}));
}

// A chunk's length is taken no further than the file's end, whatever it
// says: past it there are no more chunks, and a cut "data" gives what's
// there. A length near 2^32 used to wrap round, so the reader stayed at the
// same chunk for good.
TEST(WavReaderTest, LengthsPastTheFilesEnd) {
  const std::vector<std::int16_t> samples = {1, 2, 3};
  const auto whole = Wav::write16(samples, 8000, 1);
  constexpr std::size_t kFormat = 12, kData = 36; // (where its two chunks start)
  const auto withLength = [&](std::size_t chunk, std::uint32_t length) {
    auto bytes = whole;
    for (int i = 0; i < 4; ++i)
      bytes[chunk + 4 + i] = static_cast<std::uint8_t>(length >> (8 * i));
    return bytes;
  };
  std::vector<std::uint32_t> lengths = {0x7FFFFFFF, 0x80000000, 1000, 1001};
  for (std::uint32_t length = 0xFFFFFFF0; length != 0; ++length)
    lengths.push_back(length);
  for (const std::uint32_t length : lengths) {
    Wav::Sound sound;
    std::string error;
    EXPECT_EQ(readBack(withLength(kData, length)).samples16, samples) << length;
    auto bytes = withLength(kFormat, length);
    EXPECT_FALSE(Wav::read(bytes.data(), bytes.size(), sound, error)) << length;
    EXPECT_EQ(error, "WAV file has no samples") << length;
    bytes = withLength(kFormat, length); // a chunk it skips
    bytes[kFormat] = 'x';
    EXPECT_FALSE(Wav::read(bytes.data(), bytes.size(), sound, error)) << length;
    EXPECT_EQ(error, "WAV file has no samples") << length;
  }
}

// Files cut at each byte, and with each byte of their headers changed: read
// or refused, but nothing past their end touched (AddressSanitizer says if
// so: --config=asan-ubsan)
TEST(WavReaderTest, CutAndCorruptFiles) {
  const std::vector<std::int16_t> samples = sine(600); // (over one block of IMA-ADPCM)
  for (const auto &whole :
       {Wav::write16(samples, 8000, 2), Wav::write8(std::vector<std::int8_t>(9, 5), 8000, 1),
        Wav::writeImaAdpcm(samples, 8000)}) {
    Wav::Sound sound;
    std::string error;
    for (std::size_t size = 0; size < whole.size(); ++size) {
      const std::vector<std::uint8_t> cut(whole.begin(), whole.begin() + size);
      Wav::read(cut.data(), cut.size(), sound, error);
      EXPECT_LE(sound.samples8.size() + sound.samples16.size(), 2 * size);
    }
    for (std::size_t at = 0; at < 64 && at < whole.size(); ++at)
      for (const int value : {0x00, 0x01, 0x04, 0x05, 0x7F, 0x80, 0xF7, 0xF8, 0xFF}) {
        std::vector<std::uint8_t> bytes = whole;
        bytes[at] = static_cast<std::uint8_t>(value);
        Wav::read(bytes.data(), bytes.size(), sound, error);
        EXPECT_LE(sound.samples8.size() + sound.samples16.size(), 2 * bytes.size());
      }
  }
}

TEST(WavReaderTest, RefusesWhatItCantRead) {
  Wav::Sound sound;
  std::string error;
  const std::vector<std::uint8_t> junk = {1, 2, 3, 4};
  EXPECT_FALSE(Wav::read(junk.data(), junk.size(), sound, error));
  EXPECT_EQ(error, "not a WAV file");
  auto floatWav = Wav::write16({1, 2}, 8000, 1);
  floatWav[20] = 3; // format 3: 32-bit float
  EXPECT_FALSE(Wav::read(floatWav.data(), floatWav.size(), sound, error));
  EXPECT_EQ(error, "WAV file isn't 8- or 16-bit PCM or IMA-ADPCM");
}
