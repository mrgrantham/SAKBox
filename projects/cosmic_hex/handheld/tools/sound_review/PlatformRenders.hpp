// PlatformRenders.hpp - a version's sounds heard as each platform plays
// them, through the platforms' own code where it runs on the Mac:
//
// - ds: the DS's AudioPadd's own player (HardwareChannelsPlayer: the
//   channels, priorities and the instrument's notes for the music), its
//   channels recorded, then played as the DS's hardware plays them: each
//   IMA-ADPCM sample held from one to the next (the hardware doesn't
//   interpolate) at its channel's rate, 7-bit volume and pan, mixed at
//   32,768 Hz into 10 bits;
// - 3ds and mac: the mixing engine (Engine, as the mixing AudioPadd plays
//   it, the built-in instrument for the music), rendered offline at
//   32,728 Hz (the 3DS's DSP, its output 16-bit) or 48 kHz (a Mac's
//   device, float). The sounds loaded as each version's game loaded them:
//   Before decoded from the DS's 12 kHz IMA-ADPCM and resampled; the game's
//   now made from their recipes as they load, at the mixer's rate in float
//   (LoadMadeSound).
//
//   Bank bank = makeBank(Version::Game);
//   Stereo heard = render(Platform::Ds, bank, score);
#pragma once

#include "SoundAnalysis.hpp"
#include "Versions.hpp"

#include <ScratchPadd/Audio/Messages.hpp>

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace CosmicHex::SoundReview {

enum class Platform : std::uint8_t { Ds, ThreeDs, Mac };
inline constexpr Platform kPlatforms[] = {Platform::Ds, Platform::ThreeDs, Platform::Mac};
std::string_view nameOf(Platform platform);

// A version's sounds as the game compiles them in: made at kRate,
// rounded to 16 bits and coded as IMA-ADPCM in the DS's layout; and the
// 16-bit samples they were coded from (to measure the coding's noise)
inline constexpr std::uint32_t kRate = 12000; // (GameSoundSamples::kRate)
// ...and a person's own from the sounds folder, as it's packed for the
// platform (GameSoundSamples: IMA-ADPCM on a DS, 16-bit elsewhere)
struct FileSound {
  std::string name;
  std::span<const std::uint8_t> bytes;
  std::uint32_t rate = kRate;
  bool imaAdpcm = true;
};
struct Bank {
  Version version = Version::Game;
  std::map<std::string, std::vector<std::uint8_t>, std::less<>> imaAdpcm;
  std::map<std::string, std::vector<std::int16_t>, std::less<>> pcm16;
  std::vector<FileSound> files;
  std::size_t bytes() const;
};
Bank makeBank(Version version);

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
