// The sound files the sounds folder's build is tested with, made in code:
//   write_test_sounds FILE...
// each by its name: a tone, as long and as high as SoundsFolderBuilt_test
// says it should be heard
#include "SoundTestFiles.hpp"
#include "TestSounds.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>

int main(int argc, char **argv) {
  for (int i = 1; i < argc; ++i) {
    const std::filesystem::path path(argv[i]);
    const TestSounds::Tone *made = TestSounds::named(path.filename().string());
    if (!made) {
      std::fprintf(stderr, "there's no test sound called %s\n", argv[i]);
      return 1;
    }
    // (stereo and 24 bits, as a person's may be)
    SoundTestFiles::Wav wav{.rate = 44100, .channels = 2, .bits = 24};
    for (const double sample : SoundTestFiles::tone(made->hertz, made->seconds, wav.rate))
      wav.samples.insert(wav.samples.end(), {sample, sample});
    const SoundTestFiles::Bytes bytes = wav.bytes();
    std::ofstream(path, std::ios::binary)
        .write(reinterpret_cast<const char *>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
  }
  return 0;
}
