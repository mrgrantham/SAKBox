// DiceVariants.hpp - the other dice the owner may pick, beside the game's
// (MadeSounds' kWoodenTable: plastic dice on a wooden table): plastic dice
// on a felt tray, and wooden dice on a wooden board. Each is a DiceTable,
// made as the game's are (MadeSounds' dieKnock and diceShaken).
//
//   std::vector<float> knock = MadeSounds::dieKnock(12000, DiceVariants::feltTray(), Hit::Firm);
#pragma once

#include <ScratchPadd/Audio/MadeSounds.hpp>

#include <cstdint>
#include <string_view>
#include <vector>

namespace CosmicHex::SoundReview::DiceVariants {

// Plastic dice on a felt tray: soft and dull, a low "tup", the felt
// touching long (1.8 ms soft, 0.8 ms hard), little above 1 kHz
const ScratchPadd::Audio::MadeSounds::DiceTable &feltTray();

// Wooden dice on a wooden board: a hollow "tock", its body at 1.2 kHz
// ringing a little longer, brighter and clickier than the game's
const ScratchPadd::Audio::MadeSounds::DiceTable &woodenBoard();

// One of the dice's sounds ("rattle", "softClack", "clack", "hardClack")
// made on a table, mono at the rate given (nothing for another name)
std::vector<float> made(const ScratchPadd::Audio::MadeSounds::DiceTable &table,
                        std::string_view name, std::uint32_t sampleRate);

} // namespace CosmicHex::SoundReview::DiceVariants
