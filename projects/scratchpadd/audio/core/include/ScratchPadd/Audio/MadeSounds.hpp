#pragma once

#include <cstdint>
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
// so a DS keeps them in little memory; and soft: each rises over a
// millisecond or more and fades out by its end, with little above 3 kHz)

// A touch's tap: a short, soft tick with a ring (0.03 s)
std::vector<float> tap(std::uint32_t sampleRate);

// "No": two low, humming pulses, the second lower (0.16 s), for a touch
// that can't do anything now
std::vector<float> refusal(std::uint32_t sampleRate);

// Dice rattled and thrown: a few quick ticks over a soft rush (0.18 s)
std::vector<float> rattle(std::uint32_t sampleRate);

// A die hitting glass: a tick and a short ring (0.07 s). Played louder
// for a harder hit, a little higher or lower each time.
std::vector<float> clack(std::uint32_t sampleRate);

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

// Loops, to play with VoiceSettings::loop: the end runs on into the start
// with no click, so they play seamlessly for as long as they're wanted.
// Played faster, they sound faster (an engine revving up).

// An engine's drone: a 50 Hz hum and its harmonics, with a rumble (1 s)
std::vector<float> engine(std::uint32_t sampleRate);

// Wind: noise swelling and easing, gusting once a loop (2 s)
std::vector<float> wind(std::uint32_t sampleRate);

} // namespace ScratchPadd::Audio::MadeSounds
