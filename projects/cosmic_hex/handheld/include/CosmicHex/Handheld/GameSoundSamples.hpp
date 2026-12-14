// GameSoundSamples.hpp - Cosmic Hex's sounds, made in code (ScratchPadd's
// MadeSounds: no sound files) and rendered when the game is built, compiled
// in as IMA-ADPCM (4 bits a sample, in the DS's layout: ImaAdpcm.hpp), mono
// at kRate: a DS plays them from the program as they are, with no float
// work and no copy (AudioPadd's LoadSoundImaAdpcm), and they're small
// (short, at a low rate, a quarter of 16-bit's size:
// PlatformProfile::soundBytes). Which moment plays which is GameSounds'
// table. With them, the instrument's note (the music's: MadeSoundsImaAdpcm,
// in the program for the music already), loaded as a sound too, for a cue
// on it at the sounds' level (your turn's figure): no bytes of its own.
//
// Where float is quick (the 3DS and desktops: PlatformProfile's
// soundsMadeAsTheyLoad) each is made again as it loads, by its name, at
// the mixer's rate (LoadMadeSound): these bytes are then only its length.
//
//   for (const GameSoundSamples::Rendered &sound : GameSoundSamples::all())
//     send(LoadSoundImaAdpcm{.name = std::string(sound.name), .bytes = sound.bytes,
//                            .rate = sound.rate});
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace CosmicHex::Handheld::GameSoundSamples {

// (BUILD's render rule: the same)
inline constexpr std::uint32_t kRate = 12000;

// A sound as rendered: its name (MadeSounds' own), its bytes, IMA-ADPCM in
// the DS's layout, its rate, and whether it's the instrument's (its bytes
// the music's, not the game's own)
struct Rendered {
  std::string_view name;
  std::span<const unsigned char> bytes;
  std::uint32_t rate = kRate;
  bool instruments = false;
};

// Every one, and one by name (nothing for a name that isn't one)
std::span<const Rendered> all();
const Rendered *find(std::string_view name);

// A sound's samples (decoded, as a DS plays them), its length in seconds
// (at its rate), and the bytes of the game's own (not the instrument's)
std::vector<std::int16_t> samples(const Rendered &sound);
double seconds(const Rendered &sound);
std::size_t bytes();

} // namespace CosmicHex::Handheld::GameSoundSamples
