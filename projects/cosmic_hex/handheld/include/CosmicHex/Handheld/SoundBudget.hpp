// SoundBudget.hpp - how much of each platform the game's sounds may take, and
// what a DS's AudioPadd keeps for each: read by the game's profiles
// (PlatformProfile::soundBytes), by the tests that hold them, and by the
// program that packs the sounds folder as the game is built (pack_sounds),
// which says so when a person's files go over.
#pragma once

#include <cstddef>

namespace CosmicHex::Handheld::SoundBudget {

// A DS's: the samples in the program (the instrument's too) and what's kept
// for them
inline constexpr std::size_t kDsBytes = 24 * 1024;
// The 3DS's and a desktop's: the sounds as the mixer holds them, in float,
// stereo, at its rate: four seconds of sound in each (a desktop's rate is
// half as high again, so its share is too: at 1 MB the made sounds were
// 9 KB over); a 3DS's with a person's files as the program carries them too,
// 16 bits a sample, as that's the same memory
inline constexpr std::size_t kThreeDsBytes = 1024 * 1024;
inline constexpr std::size_t kDesktopBytes = 1536 * 1024;
inline constexpr std::size_t kMixedFrameBytes = 2 * sizeof(float);
// ...and its record of each, with its name (160 bytes on a Mac)
inline constexpr std::size_t kMixerKeepsForASound = 256;

// The rates they're mixed at (NdspOutput::kRate, DeviceOutput's), and the
// DS's samples' at most
inline constexpr unsigned kDsRate = 12000, kThreeDsRate = 32728, kDesktopRate = 48000;

// What a DS's AudioPadd keeps for its sounds: 76 bytes each, a longer name
// than fits in a string besides, and 100 for a voice (1,012 for the game's
// 12, as counted on one: GameSoundsMemory_test)
constexpr std::size_t dsKeepsFor(std::size_t nameLength) {
  return 76 + (nameLength > 15 ? nameLength + 8 : 0);
}
inline constexpr std::size_t kDsKeepsForAVoice = 100;

} // namespace CosmicHex::Handheld::SoundBudget
