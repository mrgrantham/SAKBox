#include <ScratchPadd/Audio/MadeSoundsImaAdpcm.hpp>

#include <cstddef>

// The rendered sounds, compiled in (see BUILD: embed_file)
namespace ScratchPadd::Audio::MadeSoundsImaAdpcm::Bytes {
extern const unsigned char kNote[], kKnock[];
extern const std::size_t kNoteSize, kKnockSize;
} // namespace ScratchPadd::Audio::MadeSoundsImaAdpcm::Bytes

namespace ScratchPadd::Audio::MadeSoundsImaAdpcm {

std::span<const std::uint8_t> note() { return {Bytes::kNote, Bytes::kNoteSize}; }
std::span<const std::uint8_t> knock() { return {Bytes::kKnock, Bytes::kKnockSize}; }

} // namespace ScratchPadd::Audio::MadeSoundsImaAdpcm
