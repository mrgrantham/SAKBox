// BeforeSounds.hpp - the game's nine sounds as they were before the gentler
// pass (main at 5a710c76: ScratchPadd's MadeSounds then), kept here as they
// were so the review hears each change against them. Not the game's: its
// sounds are MadeSounds' now.
//
//   std::vector<float> clack = BeforeSounds::made("clack", 12000);
#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

namespace CosmicHex::SoundReview::BeforeSounds {

// The nine, by name (as the game's were)
inline constexpr std::string_view kNames[] = {"tap",  "refusal", "rattle", "clack", "flick",
                                              "ping", "land",    "place",  "sweep"};

// One by name, mono at the rate given (nothing for a name that isn't one)
std::vector<float> made(std::string_view name, std::uint32_t sampleRate);

} // namespace CosmicHex::SoundReview::BeforeSounds
