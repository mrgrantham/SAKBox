// SearchedAdpcm.hpp - IMA-ADPCM in the DS's layout (as ImaAdpcm::forDs
// writes it, and every IMA-ADPCM decoder reads it), but each nibble chosen
// by looking ahead: of the sixteen, the one whose sample and the next
// `lookahead` (coded the usual way after it) come nearest the original.
// The decoder is the same, so a DS plays it as it is; only the encoder,
// run when the game is built, works harder.
//
//   std::vector<std::uint8_t> bytes = SearchedAdpcm::forDs(samples, 8);
#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace CosmicHex::SoundReview::SearchedAdpcm {

std::vector<std::uint8_t> forDs(std::span<const std::int16_t> samples, int lookahead);

} // namespace CosmicHex::SoundReview::SearchedAdpcm
