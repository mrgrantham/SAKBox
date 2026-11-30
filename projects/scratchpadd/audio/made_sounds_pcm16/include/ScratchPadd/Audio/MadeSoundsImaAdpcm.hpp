#pragma once

// The instrument's sounds made in code (MadeSounds' note and knock: the DS
// AudioPadd's MIDI), rendered when the program is built as IMA-ADPCM in the
// DS's layout (ImaAdpcm.hpp) at kRate, compiled in: a quarter of their
// 16-bit size (MadeSoundsPcm16's), and played by the DS's hardware from
// where they are in the program, never copied.

#include <cstdint>
#include <span>

namespace ScratchPadd::Audio::MadeSoundsImaAdpcm {

inline constexpr std::uint32_t kRate = 16384;

std::span<const std::uint8_t> note(); // MadeSounds::note(): C5, for an instrument
std::span<const std::uint8_t> knock();

} // namespace ScratchPadd::Audio::MadeSoundsImaAdpcm
