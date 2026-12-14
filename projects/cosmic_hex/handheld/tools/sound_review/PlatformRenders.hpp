// PlatformRenders.hpp - a direction's sounds heard as each platform plays
// them, through the platforms' own code where it runs on the Mac:
//
// - ds: the DS's AudioPadd's own player (HardwareChannelsPlayer: the
//   channels, priorities and the instrument's notes for the music), its
//   channels recorded, then played as the DS's hardware plays them: each
//   IMA-ADPCM sample held from one to the next (the hardware doesn't
//   interpolate) at its channel's rate, 7-bit volume and pan, mixed at
//   32,768 Hz into 10 bits;
// - 3ds and mac: the mixing engine (Engine, as the mixing AudioPadd plays
//   it: the samples decoded and resampled as they load, the built-in
//   instrument for the music), rendered offline at 32,728 Hz (the 3DS's
//   DSP, its output 16-bit) or 48 kHz (a Mac's device, float);
// - mac-made-at-load: the Mac's mixer as above, but each sound made from
//   its recipe as it loads, at the mixer's rate in float (MadeSounds'
//   own way), not decoded from the DS's 12 kHz IMA-ADPCM: what the 3DS
//   and a desktop could play, having the memory and the time to.
//
//   Bank bank = makeBank(Direction::Warm);
//   Stereo heard = render(Platform::Ds, bank, score);
#pragma once

#include "Directions.hpp"
#include "SoundAnalysis.hpp"

#include <ScratchPadd/Audio/Messages.hpp>

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace CosmicHex::SoundReview {

enum class Platform : std::uint8_t { Ds, ThreeDs, Mac, MacMadeAtLoad };
inline constexpr Platform kPlatforms[] = {Platform::Ds, Platform::ThreeDs, Platform::Mac,
                                          Platform::MacMadeAtLoad};
std::string_view nameOf(Platform platform);

// A direction's nine sounds as the game compiles them in: made at kRate,
// rounded to 16 bits and coded as IMA-ADPCM in the DS's layout; and the
// 16-bit samples they were coded from (to measure the coding's noise)
inline constexpr std::uint32_t kRate = 12000; // (GameSoundSamples::kRate)
// How the samples are coded: as the game's build codes them (each nibble
// the nearest for its sample), or searched (SearchedAdpcm: looking ahead)
enum class Coding : std::uint8_t { AsBuilt, Searched };
struct Bank {
  Direction direction = Direction::Current;
  Coding coding = Coding::AsBuilt;
  std::map<std::string, std::vector<std::uint8_t>, std::less<>> imaAdpcm;
  std::map<std::string, std::vector<std::int16_t>, std::less<>> pcm16;
  std::size_t bytes() const;
};
Bank makeBank(Direction direction, Coding coding = Coding::AsBuilt);

// The music's changes: a tune started (in place of any playing), or the
// music stopped (nothing)
struct TuneChange {
  double at = 0;
  std::optional<ScratchPadd::Audio::PlayMidiSequence> play;
};

// What to render: plays and the music's changes, each at its time, and
// how long
struct Score {
  std::vector<Play> plays;
  std::vector<TuneChange> tunes;
  double seconds = 1;
};

Stereo render(Platform platform, const Bank &bank, const Score &score);

} // namespace CosmicHex::SoundReview
