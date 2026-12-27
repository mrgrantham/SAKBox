#pragma once

// Bytes written as C++, for a program that packs a project's
// sounds into a source file the project then compiles (as tools/embed_file
// does for one file).

#include <cstdint>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ScratchPadd::Audio::SoundFiles {

// `alignas(4) const unsigned char NAME[]`: the DS's sound hardware reads
// whole words, so they start on one
void writeBytes(std::ostream &out, std::string_view name, std::span<const std::uint8_t> bytes);

// Samples as bytes, the low one first
std::vector<std::uint8_t> bytesOf(std::span<const std::int16_t> samples);

// `text` as a C++ string
std::string quoted(std::string_view text);

} // namespace ScratchPadd::Audio::SoundFiles
