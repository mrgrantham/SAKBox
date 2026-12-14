// Directions.hpp - the sound review's directions: the game's sounds as
// they are, and the candidates, each a set of recipes (CandidateSounds)
// and a way of playing the game's moments with them (loudness, pitch, and
// for "fewer" which are played at all). A game's moments, heard as the
// game played them (a scripted game's SoundLog and its sends), become
// each direction's plays.
//
//   for (const Play &play : playsOf(Direction::Warm, heard)) ...
#pragma once

#include <CosmicHex/Handheld/GameSounds.hpp>
#include <ScratchPadd/Audio/Voice.hpp>

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace CosmicHex::SoundReview {

enum class Direction : std::uint8_t {
  Current, // the game's sounds and table, as they are
  Gentle,  // A: the same sounds, gentler (lower low-pass, eased starts), and quieter
  Warm,    // B: a palette tuned to the music's key (wood and mallets), levels by role
  Fewer,   // C: B's palette, and fewer, clearer sounds (knocks thinned, bursts as one)
};
inline constexpr Direction kDirections[] = {Direction::Current, Direction::Gentle, Direction::Warm,
                                            Direction::Fewer};
std::string_view keyOf(Direction direction);   // (a file name's: "b-warm")
std::string_view titleOf(Direction direction); // (a heading's)

// A direction's recipe for one of the nine sounds, mono at `rate`
std::vector<float> recipe(Direction direction, std::string_view sound, std::uint32_t rate);

// A moment as the game played it: when (its clock's seconds), which, and
// how (the table's loudness and pitch already in), and whether in a bot's
// turn
struct Heard {
  double at = 0;
  Handheld::SoundMoment moment{};
  ScratchPadd::Audio::VoiceSettings settings;
  bool bot = false;
};

// A sound to play: when, which (a sound's name), how
struct Play {
  double at = 0;
  std::string sound;
  ScratchPadd::Audio::VoiceSettings settings;
};

// A moment's play as a direction plays it (nothing: not played)
std::optional<Play> playOf(Direction direction, const Heard &heard);
// A game's moments as a direction plays them, in order (Fewer drops some
// by what came before)
std::vector<Play> playsOf(Direction direction, std::span<const Heard> heard);

// How loud a direction plays a moment, before the settings' level (its
// table's volume)
float volumeOf(Direction direction, Handheld::SoundMoment moment);

} // namespace CosmicHex::SoundReview
