// GameSoundSamples.hpp - Cosmic Hex's sounds, made in code (ScratchPadd's
// MadeSounds: no sound files) and rendered when the game is built, compiled
// in as 16-bit mono samples at kRate: a DS loads them with no float work
// (AudioPadd's LoadSoundPcm16), and keeps them in little memory (short, and
// at a low rate: PlatformProfile::soundBytes). Which moment plays which is
// GameSounds' table.
//
//   for (const GameSoundSamples::Rendered &sound : GameSoundSamples::all())
//     send(LoadSoundPcm16{.name = std::string(sound.name), .samples = ..samples(sound)..});
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace CosmicHex::Handheld::GameSoundSamples {

// (BUILD's render rule: the same)
inline constexpr std::uint32_t kRate = 12000;

// A sound as rendered: its name (MadeSounds' own) and its bytes,
// little-endian 16-bit samples
struct Rendered {
  std::string_view name;
  std::span<const unsigned char> bytes;
};

// Every one, and one by name (nothing for a name that isn't one)
std::span<const Rendered> all();
const Rendered *find(std::string_view name);

// A sound's samples, its length in seconds (at kRate), and the bytes of all
std::vector<std::int16_t> samples(const Rendered &sound);
double seconds(const Rendered &sound);
std::size_t bytes();

} // namespace CosmicHex::Handheld::GameSoundSamples
