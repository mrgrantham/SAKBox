// GameSoundSamples.hpp - Cosmic Hex's sounds as the game carries them: the
// ones it makes itself (ScratchPadd's MadeSounds, in code), and a person's
// own from the sounds folder (projects/cosmic_hex/sounds, whose README says
// how), each for one moment, in place of the made sound there. They're made
// ready for each platform when the game is built (pack_sounds: one
// generated source each, a Pack), and compiled in:
//
// - On a DS all are IMA-ADPCM (4 bits a sample, in the DS's layout:
//   ImaAdpcm.hpp), mono at kRate or under: it plays them from the program as
//   they are, with no float work and no copy (AudioPadd's
//   LoadSoundImaAdpcm), and they're small (PlatformProfile::soundBytes).
// - Where float is quick (the 3DS and desktops: PlatformProfile's
//   soundsMadeAsTheyLoad) a made sound is made again as it loads, by its
//   name, at the mixer's rate (LoadMadeSound): its bytes here are then only
//   its length. A person's are 16-bit, mono, at the mixer's rate.
//
// Which moment plays which made sound is GameSounds' table; a moment with a
// file plays the file. A made sound no moment plays any more isn't carried.
// With them, the instrument's note (the music's: MadeSoundsImaAdpcm, in the
// program for the music already), loaded as a sound too, for a cue on it at
// the sounds' level (your turn's figure): no bytes of its own.
//
//   for (const GameSoundSamples::Rendered &sound : GameSoundSamples::all())
//     send(LoadSoundImaAdpcm{.name = std::string(sound.name), .bytes = sound.bytes,
//                            .rate = sound.rate});
#pragma once

#include <CosmicHex/Handheld/GameTunes.hpp>
#include <ScratchPadd/Audio/MidiSequence.hpp>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace CosmicHex::Handheld {
enum class SoundMoment : std::uint8_t; // (GameSounds.hpp's)
}

namespace CosmicHex::Handheld::GameSoundSamples {

// (the made sounds' on a DS, and the most a file's there)
inline constexpr std::uint32_t kRate = 12000;

enum class Coding : std::uint8_t { ImaAdpcm, Pcm16 };

// A sound as carried: its name (MadeSounds' own, or its file's:
// "dice-throw.wav"), its bytes, its rate, whether it's the instrument's (its
// bytes the music's, not the game's own), how it's coded (16-bit: the low
// byte first), and the moment a person's file is for (a SoundMoment's
// number; -1: a made sound)
struct Rendered {
  std::string_view name;
  std::span<const unsigned char> bytes;
  std::uint32_t rate = kRate;
  bool instruments = false;
  Coding coding = Coding::ImaAdpcm;
  std::int8_t moment = -1;
  bool file() const { return moment >= 0; }
};

// A person's MIDI file for one of the tunes: its events and its length, in
// kTuneTicksPerSecond (on a DS the notes' starts alone: they ring out there)
struct TuneFile {
  Tune tune{};
  std::span<const ScratchPadd::Audio::MidiSequence::Timed> events;
  std::uint32_t length = 0;
};

// What a platform carries
struct Pack {
  std::span<const Rendered> sounds;
  std::span<const TuneFile> tunes;
};
// (generated: //projects/cosmic_hex/sounds; each in a library of its own.
// The console's builds have only theirs, the game on a desktop kDesktop.
// kMade: a DS's with no files, the game's own sounds alone)
namespace Packs {
extern const Pack kDs, kThreeDs, kDesktop, kMade;
}

// The pack the game plays: this platform's, unless told another (the tools
// and tests that play a DS's on a computer, or the game's own sounds
// whatever's in the folder)
const Pack &pack();
void use(const Pack &pack);

// Every sound, and one by name (nothing for a name that isn't one)
std::span<const Rendered> all();
const Rendered *find(std::string_view name);
// A person's file for a moment, and for a tune (nothing: the game's own)
const Rendered *fileFor(SoundMoment moment);
const TuneFile *fileFor(Tune tune);

// A sound's samples (decoded, as a DS plays them), its length in seconds
// (at its rate), and the bytes of the game's own (not the instrument's)
std::vector<std::int16_t> samples(const Rendered &sound);
double seconds(const Rendered &sound);
std::size_t bytes();

} // namespace CosmicHex::Handheld::GameSoundSamples
