// What the engine keeps for a sound, counted by the counting allocator: a
// float for each frame of each of its channels, so a sound of one channel
// (every one made in code) isn't kept twice over
#include <ScratchPadd/Audio/Engine.hpp>
#include <ScratchPadd/Audio/Output.hpp>
#include <ScratchPadd/MemoryStats.hpp>

#include <gtest/gtest.h>
#include <miniaudio/miniaudio.h>

#include <cstdint>
#include <string>
#include <vector>

using namespace ScratchPadd::Audio;

namespace {

constexpr std::uint32_t kRate = 48000;

// The bytes kept once `load` has loaded a sound into an engine, for each of
// a second's frames
template <typename Load> double bytesAFrame(const Load &load) {
  OfflineOutput output(kRate);
  Engine engine(output);
  ScratchPadd::MemoryStats::Reader reader;
  const std::int64_t before = reader.take().all.inUse;
  const LoadResult result = load(engine);
  EXPECT_TRUE(result.ok) << result.error;
  return static_cast<double>(reader.take().all.inUse - before) / kRate;
}

// A second of silence in a WAV file with `channels`
std::string aSecond(const std::string &name, std::uint32_t channels) {
  const std::string path = testing::TempDir() + name;
  const ma_encoder_config config =
      ma_encoder_config_init(ma_encoding_format_wav, ma_format_f32, channels, kRate);
  ma_encoder encoder;
  EXPECT_EQ(ma_encoder_init_file(path.c_str(), &config, &encoder), MA_SUCCESS);
  const std::vector<float> silence(static_cast<std::size_t>(channels) * kRate);
  ma_uint64 written = 0;
  ma_encoder_write_pcm_frames(&encoder, silence.data(), kRate, &written);
  ma_encoder_uninit(&encoder);
  return path;
}

} // namespace

// (an eighth more allowed, as an allocator rounds a big block up)
TEST(EngineMemoryTest, ASoundIsKeptInItsOwnChannels) {
  ASSERT_TRUE(ScratchPadd::MemoryStats::linked());
  for (const std::uint32_t channels : {1u, 2u}) {
    const double most = 1.125 * static_cast<double>(channels * sizeof(float));
    const std::vector<float> samples(static_cast<std::size_t>(channels) * kRate);
    EXPECT_LE(bytesAFrame([&](Engine &engine) {
                return engine.loadSamples("made", samples.data(), samples.size(), kRate, channels);
              }),
              most)
        << channels << " channels, made in code";
    const std::string path = aSecond("second" + std::to_string(channels) + ".wav", channels);
    EXPECT_LE(bytesAFrame([&](Engine &engine) { return engine.loadFile("file", path); }), most)
        << channels << " channels, from a file";
  }
  // More than two are mixed down to two
  const std::string path = aSecond("second6.wav", 6);
  EXPECT_LE(bytesAFrame([&](Engine &engine) { return engine.loadFile("file", path); }),
            1.125 * 2 * sizeof(float));
}
