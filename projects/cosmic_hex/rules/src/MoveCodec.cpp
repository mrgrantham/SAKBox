// MoveCodec.cpp - moves as bytes (MoveCodec.hpp).
#include <CosmicHex/MoveCodec.hpp>

namespace CosmicHex {

namespace {

void put32(std::string &out, std::uint32_t value) {
  for (int shift = 0; shift < 32; shift += 8)
    out += static_cast<char>((value >> shift) & 0xffu);
}

std::uint32_t get32(std::string_view bytes) {
  std::uint32_t value = 0;
  for (std::size_t i = 0; i < 4; ++i)
    value |= static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[i])) << (8 * i);
  return value;
}

// (an int's bits as they are, and back: -1 is ff ff ff ff)
std::uint32_t bitsOf(int value) { return static_cast<std::uint32_t>(value); }
int fromBits(std::uint32_t bits) { return static_cast<int>(bits); }

} // namespace

std::string encodeAction(const Action &action) {
  std::string out;
  out.reserve(kActionBytes);
  out += static_cast<char>(action.kind);
  for (int field : {action.a, action.b, action.c})
    put32(out, bitsOf(field));
  return out;
}

std::optional<Action> decodeAction(std::string_view bytes) {
  if (bytes.size() != kActionBytes)
    return std::nullopt;
  const auto kind = static_cast<std::uint8_t>(bytes[0]);
  if (kind > static_cast<std::uint8_t>(kLastActionKind))
    return std::nullopt;
  return Action{.kind = static_cast<Action::Kind>(kind),
                .a = fromBits(get32(bytes.substr(1))),
                .b = fromBits(get32(bytes.substr(5))),
                .c = fromBits(get32(bytes.substr(9)))};
}

std::string encodeMove(const NumberedMove &move) {
  std::string out;
  out.reserve(kNumberedMoveBytes);
  put32(out, move.number);
  out += encodeAction(move.action);
  put32(out, move.checksum);
  return out;
}

std::optional<NumberedMove> decodeMove(std::string_view bytes) {
  if (bytes.size() != kNumberedMoveBytes)
    return std::nullopt;
  const std::optional<Action> action = decodeAction(bytes.substr(4, kActionBytes));
  if (!action)
    return std::nullopt;
  return NumberedMove{
      .number = get32(bytes), .action = *action, .checksum = get32(bytes.substr(4 + kActionBytes))};
}

std::optional<std::string> versionMismatch(int theirs) {
  if (theirs == Game::kRulesVersion)
    return std::nullopt;
  return "another version of Cosmic Hex (update both)";
}

} // namespace CosmicHex
