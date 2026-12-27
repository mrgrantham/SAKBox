#pragma once

// The sounds folder's build tested: the files write_test_sounds makes for
// it, and what SoundsFolderBuilt_test should then find compiled in

#include <string_view>

namespace TestSounds {

struct Tone {
  std::string_view file;
  double hertz, seconds;
};
inline constexpr Tone kTones[] = {
    {"dice-throw.wav", 700, 0.15},
    {"dice-throw.ds.wav", 900, 0.05},
    {"banner.wav", 500, 0.1},
    {"tap.wav", 600, 0.03},
};

inline const Tone *named(std::string_view file) {
  for (const Tone &tone : kTones)
    if (tone.file == file)
      return &tone;
  return nullptr;
}

} // namespace TestSounds
