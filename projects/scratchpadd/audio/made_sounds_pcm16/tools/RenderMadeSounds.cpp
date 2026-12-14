// Writes the sounds made in code (MadeSounds.hpp) as raw 16-bit mono
// samples, little-endian, at a rate given, for programs to carry built in
// (see MadeSoundsPcm16.hpp, and Cosmic Hex's GameSoundSamples.hpp); or,
// with --ima-adpcm, as IMA-ADPCM in the DS's layout (ImaAdpcm.hpp: a
// quarter of the size, played by the DS's hardware as it is). Run by Bazel
// when they're built.
//
//   render_made_sounds RATE [--ima-adpcm] NAME=PATH...   e.g. 16384 chime=chime.pcm16
#include <ScratchPadd/Audio/ImaAdpcm.hpp>
#include <ScratchPadd/Audio/MadeSounds.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

int main(int argc, char **argv) {
  using namespace ScratchPadd::Audio;
  if (argc < 3) {
    std::fprintf(stderr, "usage: %s RATE [--ima-adpcm] NAME=PATH...\n", argv[0]);
    return 1;
  }
  const auto rate = static_cast<std::uint32_t>(std::strtoul(argv[1], nullptr, 10));
  const bool imaAdpcm = std::string(argv[2]) == "--ima-adpcm";
  for (int i = imaAdpcm ? 3 : 2; i < argc; ++i) {
    const std::string arg = argv[i];
    const auto equals = arg.find('=');
    const std::vector<float> made = equals == std::string::npos
                                        ? std::vector<float>{}
                                        : MadeSounds::made(arg.substr(0, equals), rate);
    if (made.empty()) {
      std::fprintf(stderr, "no sound like %s\n", arg.c_str());
      return 1;
    }
    std::vector<std::int16_t> samples;
    samples.reserve(made.size());
    for (const float sample : made)
      samples.push_back(
          static_cast<std::int16_t>(std::lround(std::clamp(sample, -1.0f, 1.0f) * 32767)));
    std::vector<std::uint8_t> bytes;
    if (imaAdpcm) {
      bytes = ImaAdpcm::forDs(samples);
    } else {
      for (const std::int16_t value : samples) {
        bytes.push_back(static_cast<std::uint8_t>(value & 0xFF));
        bytes.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFF));
      }
    }
    std::ofstream out(arg.substr(equals + 1), std::ios::binary);
    out.write(reinterpret_cast<const char *>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
  }
  return 0;
}
