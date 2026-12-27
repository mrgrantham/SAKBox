// PackSounds.hpp - Cosmic Hex's sounds folder (projects/cosmic_hex/sounds)
// made into what one platform plays: a person's files converted, the made
// sounds that platform's moments still play; checked against what the
// platform can hold, each thing wrong said for the person whose
// file it is. The names come from the game's own table (GameSounds), so a
// moment added there can have a file at once.
//
// Run as the game is built (pack_sounds).
//
//   std::vector<std::string> problems;
//   const Packed packed = pack(Platform::Ds, files, problems);
//   if (problems.empty())
//     writeSource(out, packed, "kDs");
#pragma once

#include <CosmicHex/Handheld/GameSoundSamples.hpp>
#include <CosmicHex/Handheld/GameSounds.hpp>
#include <ScratchPadd/Audio/SoundFiles/SoundFolder.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace CosmicHex::SoundsFolder {

enum class Platform : std::uint8_t { Ds, ThreeDs, Desktop };
inline constexpr std::array<Platform, 3> kPlatforms{Platform::Ds, Platform::ThreeDs,
                                                    Platform::Desktop};
// (as in a file's name: tap.ds.wav)
std::string_view nameOf(Platform platform);
std::optional<Platform> platformNamed(std::string_view name);

// The longest a sound can be (seconds)
inline constexpr double kMostSoundSeconds = 2;

// Every name the folder can hold a file for, from the game's tables
ScratchPadd::Audio::SoundFiles::FolderNames folderNames();
std::string fileNameOf(Handheld::SoundMoment moment);

struct PackedSound {
  std::string name; // (a made sound's, or a file's: "dice-throw.wav")
  std::vector<std::uint8_t> bytes;
  std::uint32_t rate = 0;
  bool instruments = false; // (the instrument's note: its bytes the music's)
  Handheld::GameSoundSamples::Coding coding = Handheld::GameSoundSamples::Coding::ImaAdpcm;
  std::optional<Handheld::SoundMoment> moment; // (a file's)
  double seconds = 0;
  std::size_t takes = 0; // (of the platform's share)
};
struct Packed {
  Platform platform{};
  std::vector<PackedSound> sounds;
  // Of the platform's memory for sounds: all these take (on a DS the
  // instrument's too), and its share
  std::size_t takes = 0, share = 0;
};

// What `platform` plays with `files` (every one in the folder) there; what's
// wrong with any, a line each in `problems`
Packed pack(Platform platform, std::span<const ScratchPadd::Audio::SoundFiles::FolderFile> files,
            std::vector<std::string> &problems);

// It as C++: GameSoundSamples::Packs::SYMBOL
void writeSource(std::ostream &out, const Packed &packed, std::string_view symbol);

} // namespace CosmicHex::SoundsFolder
