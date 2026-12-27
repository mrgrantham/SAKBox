// pack_sounds - Cosmic Hex's sounds folder made into one platform's sounds, as
// C++ (PackSounds.hpp). Run by the build, for each platform
// (//projects/cosmic_hex/sounds):
//
//   pack_sounds PLATFORM SYMBOL OUT.cpp [FILES...]
//
// What's wrong with the files is said on the error output, a paragraph each,
// and nothing's written.
#include "PackSounds.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

int main(int argc, char **argv) {
  using namespace CosmicHex::SoundsFolder;
  const auto platform = argc > 3 ? platformNamed(argv[1]) : std::nullopt;
  if (!platform) {
    std::fprintf(stderr, "usage: %s ds|3ds|desktop SYMBOL OUT.cpp [FILES...]\n", argv[0]);
    return EXIT_FAILURE;
  }
  std::vector<ScratchPadd::Audio::SoundFiles::FolderFile> files;
  for (int i = 4; i < argc; ++i)
    files.emplace_back(std::filesystem::path(argv[i]));
  std::vector<std::string> problems;
  const Packed packed = pack(*platform, files, problems);
  if (!problems.empty()) {
    std::fprintf(stderr, "\nCosmic Hex's sounds folder has something to put right:\n\n");
    for (const std::string &problem : problems)
      std::fprintf(stderr, "  %s\n\n", problem.c_str());
    return EXIT_FAILURE;
  }
  std::ofstream out(argv[3], std::ios::binary);
  writeSource(out, packed, argv[2]);
  out.close();
  if (!out) {
    std::fprintf(stderr, "can't write %s\n", argv[3]);
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
