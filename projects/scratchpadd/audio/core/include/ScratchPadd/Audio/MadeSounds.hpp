#pragma once

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

// Sounds made in code, so programs can make noise without sound files:
// mono samples at `sampleRate`, to load with Engine::loadSamples (or
// AudioPadd's LoadSoundSamples). Each peaks at 0.9, a little under full
// scale.
namespace ScratchPadd::Audio::MadeSounds {

// A soft bell: two sine partials dying away over 0.8 s, at 880 Hz (A5)
std::vector<float> chime(std::uint32_t sampleRate);

// Two things knocking together: a click of noise and a low, quickly damped
// tone (0.3 s). Played higher for small, light things, lower for big ones.
std::vector<float> knock(std::uint32_t sampleRate);

// A blast: a burst of noise and a deep, falling rumble dying away over
// about 2 s
std::vector<float> blast(std::uint32_t sampleRate);

// A note: C5 (523 Hz), a soft attack, brighter for its first tenth of a
// second, ringing down over 1.5 s and fading out at its end, like a
// vibraphone. The DS's AudioPadd plays it at each MIDI note's pitch, as its
// instrument.
std::vector<float> note(std::uint32_t sampleRate);

// The C5 that note() plays, as a MIDI key
inline constexpr int kNoteKey = 72;

// A gunshot: a crack of noise and a low thump (0.4 s). Played lower for a
// bigger gun.
std::vector<float> shot(std::uint32_t sampleRate);

// A ray gun's zap: a buzzing tone falling from 1600 Hz to 200 Hz (0.3 s)
std::vector<float> zap(std::uint32_t sampleRate);

// Something rushing past or up: noise swelling and fading, its pitch
// rising (0.8 s). A firework's launch, a fireball.
std::vector<float> whoosh(std::uint32_t sampleRate);

// A firework's crackle: pops scattered over 1.2 s, thinning out
std::vector<float> crackle(std::uint32_t sampleRate);

// A game's answers to a touch, and its small sounds (Cosmic Hex's: short,
// so a DS keeps them in little memory; and gentle: each eased in over a
// few milliseconds and out by its end, through two gentle low-passes, so
// that little is left above 2 kHz)

// A touch's tap: a short, soft tick with a ring (0.03 s)
std::vector<float> tap(std::uint32_t sampleRate);

// "No": two low, humming pulses, the second lower (0.16 s), for a touch
// that can't do anything now
std::vector<float> refusal(std::uint32_t sampleRate);

// Dice shaken in a hand and thrown: diceShaken on kFeltTray (0.13 s)
std::vector<float> rattle(std::uint32_t sampleRate);

// A die knocking on a felt tray: dieKnock on kFeltTray, a firm hit
// (0.04 s), and a soft and a hard one: played louder for a harder hit, and
// the knock for how hard, so a harder hit sounds brighter too
std::vector<float> clack(std::uint32_t sampleRate);
std::vector<float> softClack(std::uint32_t sampleRate);
std::vector<float> hardClack(std::uint32_t sampleRate);

// A card flicked over: a papery snap (0.09 s)
std::vector<float> flick(std::uint32_t sampleRate);

// A result: two soft bell notes, the second a fifth higher (0.3 s)
std::vector<float> ping(std::uint32_t sampleRate);

// A card landing: a soft, low pat (0.06 s)
std::vector<float> land(std::uint32_t sampleRate);

// A piece set down on a board: a hollow wooden knock with a soft tick
// (0.14 s)
std::vector<float> place(std::uint32_t sampleRate);

// Something sweeping in (a banner): a short rush of noise, its pitch
// rising (0.22 s)
std::vector<float> sweep(std::uint32_t sampleRate);

// Things of several parts one after another, as long as a small picture of
// them takes (Cosmic Hex's planets turned over), each as gentle as those
// above

// Four drops letting go: each a round "bloop", its pitch sliding up (0.62 s)
std::vector<float> drips(std::uint32_t sampleRate);

// A small flame catching: a soft puff, and six sparks in it (0.5 s)
std::vector<float> flame(std::uint32_t sampleRate);

// Four small glass rings, each with a partial a little off the octave, as
// glass has (0.75 s)
std::vector<float> glass(std::uint32_t sampleRate);

// Three wooden plucks, each higher than the last and bent up as it springs
// (0.5 s)
std::vector<float> plucks(std::uint32_t sampleRate);

// Chips of stone landing: five small, dull knocks, thinning out (0.62 s)
std::vector<float> stones(std::uint32_t sampleRate);

// A quick, bright run up: four soft bells, G5 to G6 (0.48 s)
std::vector<float> runUp(std::uint32_t sampleRate);

// Dice, made as a struck thing sounds (modal synthesis, as van den Doel,
// Kry and Pai's FoleyAutomatic; Gregory, Game Engine Architecture 15.6's
// "physically-based sound synthesis"): a hit is a push, half a sine as
// long as the two touch, which rings each of the struck things' modes, each
// a short ring dying away at its own rate (the higher, the sooner, as
// wood's do). A harder hit touches for less time, so it rings the higher
// modes more: brighter as well as louder. Many short modes, not one long
// one, are what make a knock a knock and not a beep.

// A mode: its frequency (Hz), how much a hit rings it, and how long it
// takes to die to a third (seconds)
struct Mode {
  float frequency, loudness, decay;
};

// The dice and what they land on: the modes a die knocking on it rings
// (its body, and the die's own), how long a soft and a hard hit touch for
// (seconds), and the modes two dice ring knocking together in a hand
// (muffled by it), and for how long they touch
struct DiceTable {
  std::span<const Mode> knock;
  float softContact, hardContact;
  std::span<const Mode> together;
  float togetherContact;
};

// Plastic dice on a felt tray (the game's): soft and dull, a low "tup",
// little above 1 kHz, the felt touching long (1.8 ms soft, 0.8 ms hard)
extern const DiceTable kFeltTray;

// Plastic dice on a wooden table: a short, woody knock, its body about
// 640 Hz to 1.5 kHz, a little low thump of the table under it
extern const DiceTable kWoodenTable;

// How hard a die hit: a soft touch, a firm knock, a hard one
enum class Hit : std::uint8_t { Soft, Firm, Hard };

// A die knocking on the table, hit as hard as it says (0.04 s)
std::vector<float> dieKnock(std::uint32_t sampleRate, const DiceTable &table, Hit hit);

// Dice shaken in a hand and let go: ten knocks together, each a little
// different, muffled by the hand, over a soft rush (0.13 s)
std::vector<float> diceShaken(std::uint32_t sampleRate, const DiceTable &table);

// Loops, to play with VoiceSettings::loop: the end runs on into the start
// with no click, so they play seamlessly for as long as they're wanted.
// Played faster, they sound faster (an engine revving up).

// An engine's drone: a 50 Hz hum and its harmonics, with a rumble (1 s)
std::vector<float> engine(std::uint32_t sampleRate);

// Wind: noise swelling and easing, gusting once a loop (2 s)
std::vector<float> wind(std::uint32_t sampleRate);

// A sound here by its name ("chime", "softClack", ... as its function's),
// made at the rate given: nothing for a name that isn't one. AudioPadd's
// LoadMadeSound, and the build's render_made_sounds, make them by name.
std::vector<float> made(std::string_view name, std::uint32_t sampleRate);

} // namespace ScratchPadd::Audio::MadeSounds
