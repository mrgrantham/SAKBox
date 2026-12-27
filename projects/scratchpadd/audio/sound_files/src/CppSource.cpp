#include <ScratchPadd/Audio/SoundFiles/CppSource.hpp>

#include <cstddef>

namespace ScratchPadd::Audio::SoundFiles {

void writeBytes(std::ostream &out, std::string_view name, std::span<const std::uint8_t> bytes) {
  constexpr std::size_t kInARow = 24;
  out << "alignas(4) const unsigned char " << name << "[] = {";
  for (std::size_t i = 0; i < bytes.size(); ++i)
    out << (i % kInARow == 0 ? "\n" : "") << static_cast<int>(bytes[i]) << ",";
  out << "};\n";
}

void writeEvents(std::ostream &out, std::string_view name,
                 std::span<const MidiSequence::Timed> events) {
  constexpr std::size_t kInARow = 6;
  out << "const ScratchPadd::Audio::MidiSequence::Timed " << name << "[] = {";
  for (std::size_t i = 0; i < events.size(); ++i)
    out << (i % kInARow == 0 ? "\n" : "") << "{" << events[i].frame << ",{"
        << static_cast<int>(events[i].event.status) << ","
        << static_cast<int>(events[i].event.data1) << "," << static_cast<int>(events[i].event.data2)
        << "}},";
  out << "};\n";
}

std::vector<std::uint8_t> bytesOf(std::span<const std::int16_t> samples) {
  std::vector<std::uint8_t> bytes;
  bytes.reserve(2 * samples.size());
  for (const std::int16_t sample : samples) {
    bytes.push_back(static_cast<std::uint8_t>(sample & 0xFF));
    bytes.push_back(static_cast<std::uint8_t>((sample >> 8) & 0xFF));
  }
  return bytes;
}

std::string quoted(std::string_view text) {
  std::string out = "\"";
  for (const char letter : text) {
    if (letter == '"' || letter == '\\')
      out += '\\';
    out += letter;
  }
  return out + "\"";
}

} // namespace ScratchPadd::Audio::SoundFiles
