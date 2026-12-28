// Versions.hpp - the versions of the game's sounds the review compares:
// as they were before the gentler pass (BeforeSounds' recipes and the
// table as it was), as the game makes them now (MadeSounds and GameSounds'
// table: gentler, quieter, the dice on a felt tray), and the game's
// with the other dice the owner may pick (DiceVariants). A game's moments,
// heard as the game played them (a scripted game's sends), become each
// version's plays.
//
//   for (const Play &play : playsOf(Version::Before, heard)) ...
#pragma once

#include <CosmicHex/Handheld/GameSounds.hpp>
#include <ScratchPadd/Audio/Voice.hpp>

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace CosmicHex::SoundReview {

enum class Version : std::uint8_t {
  Before,     // the sounds and the table before the gentler pass
  Game,       // the game's now: gentler and quieter, plastic dice on a felt tray
  TableDice,  // ...with plastic dice on a wooden table (the game's before)
  WoodenDice, // ...with wooden dice on a wooden board
};
inline constexpr Version kVersions[] = {Version::Before, Version::Game, Version::TableDice,
                                        Version::WoodenDice};
std::string_view keyOf(Version version);     // (a file name's: "before", "after")
std::string_view diceKeyOf(Version version); // (the dice's: "before", "felt", "table", "wooden")

// The sounds a version has, by name (Before: the nine; the rest: the game's,
// the knock in three takes), and each one's recipe, mono at a rate
std::span<const std::string_view> soundsOf(Version version);
std::vector<float> recipe(Version version, std::string_view sound, std::uint32_t rate);

// A moment as the game played it: when (its clock's seconds), which, the
// sound it sent (a knock's take) and how (the table's loudness and pitch
// already in), and whether in a bot's turn
struct Heard {
  double at = 0;
  Handheld::SoundMoment moment{};
  std::string sound;
  ScratchPadd::Audio::VoiceSettings settings;
  bool bot = false;
};

// A sound to play: when, which (a sound's name), how
struct Play {
  double at = 0;
  std::string sound;
  ScratchPadd::Audio::VoiceSettings settings;
};

// A game heard as a DS plays it (the review's: Packs::kMade), as a platform
// that carries every sound does: a moment that's a figure of notes there
// (SoundCue::figure), its own sound, once
std::vector<Heard> asMade(std::span<const Heard> heard);

// A moment's play as a version plays it: the game's versions as the game
// sent it; Before with the sound, loudness and pitch its table had (the
// game's taken out, its put in)
Play playOf(Version version, const Heard &heard);
std::vector<Play> playsOf(Version version, std::span<const Heard> heard);

// How loud a version plays a moment, before the settings' level (its
// table's volume)
float volumeOf(Version version, Handheld::SoundMoment moment);

} // namespace CosmicHex::SoundReview
