// CandidateSounds.hpp - the sound review's candidate recipes (not the
// game's: its sounds are ScratchPadd's MadeSounds, played from GameSounds'
// table). Each is a mono sound at a rate, peaking at 0.9 as every made
// sound does (so IMA-ADPCM's 4 bits keep their detail), under the same
// names as the game's nine.
//
// - gentle: the game's own sounds, made gentler after the fact: through a
//   second, lower low-pass, their first milliseconds eased in (a raised
//   cosine), and their last faded out. Nothing else about them changes.
// - warm: a palette made again, tuned to the game's music (D minor: D, F,
//   G, A and C): wooden and mallet tones (a sine and a quiet partial or
//   two, as a marimba's or a wood block's) in place of noise ticks and
//   high rings, all below about 2.5 kHz, rising over 2 to 10 ms.
//
//   std::vector<float> tap = CandidateSounds::gentle("tap", 12000);
#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

namespace CosmicHex::SoundReview::CandidateSounds {

// The nine sounds' names, as the game's (GameSoundSamples')
inline constexpr std::string_view kNames[] = {"tap",  "refusal", "rattle", "clack", "flick",
                                              "ping", "land",    "place",  "sweep"};

// Each recipe by name (an empty sound for a name that isn't one)
std::vector<float> current(std::string_view name, std::uint32_t rate);
std::vector<float> gentle(std::string_view name, std::uint32_t rate);
std::vector<float> warm(std::string_view name, std::uint32_t rate);

} // namespace CosmicHex::SoundReview::CandidateSounds
