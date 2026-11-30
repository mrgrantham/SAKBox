// MoveCodec.hpp - Cosmic Hex's moves as bytes, to send between devices:
// each field written on its own, in a fixed order and byte order, so the
// bytes are the same on every device whatever its padding or the size of
// its int, and nothing in them is left over from memory. An action is 13
// bytes: its kind (1), then a, b and c (4 each, little-endian, two's
// complement). A move as the host sends it adds its number and the open
// state's checksum after it (Views.hpp): 21 bytes.
//
//   const std::string bytes = encodeAction(action);
//   const std::optional<Action> back = decodeAction(bytes);   // nothing if it isn't one
//
// Every device must play by the same rules, as each applies the moves
// itself: the rules version (Game::kRulesVersion) is compared once, when a
// device joins (versionMismatch), not sent with each move. A new kind of
// action, a field of one used another way, or a change to these bytes is a
// new rules version.
#pragma once

#include <CosmicHex/Rules.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace CosmicHex {

inline constexpr std::size_t kActionBytes = 13;
// The last kind of action: decoding refuses any after it
inline constexpr Action::Kind kLastActionKind = Action::Kind::DealStartCard;

std::string encodeAction(const Action &action);
// Nothing if the bytes aren't an action (another length, or a kind there isn't)
std::optional<Action> decodeAction(std::string_view bytes);

// A move as the host sends it to a player: its number in the game (from 1,
// so a device sees one missed), the action (as that player sees it:
// redactFor), and the checksum of the open state after it (publicChecksum)
struct NumberedMove {
  std::uint32_t number = 0;
  Action action;
  std::uint32_t checksum = 0;
  bool operator==(const NumberedMove &) const = default;
};
inline constexpr std::size_t kNumberedMoveBytes = 4 + kActionBytes + 4;

std::string encodeMove(const NumberedMove &move);
std::optional<NumberedMove> decodeMove(std::string_view bytes);

// Why a device on rules version `theirs` can't play with this one
// ("another version of Cosmic Hex (update both)"), or nothing if it can
std::optional<std::string> versionMismatch(int theirs);

} // namespace CosmicHex
