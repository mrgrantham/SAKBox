// Moves as bytes: every kind of action through its 13 bytes and back, with
// negative fields and the extremes of an int; the bytes themselves pinned
// (little-endian, field by field), so a change to them is seen; a numbered
// move's 21 bytes; anything else refused; and the rules version compared.
#include <CosmicHex/MoveCodec.hpp>

#include <gtest/gtest.h>

#include <array>
#include <climits>
#include <string>

namespace CosmicHex {
namespace {

using Kind = Action::Kind;

TEST(MoveCodecTest, EveryKindOfActionRoundTrips) {
  for (int kind = 0; kind <= static_cast<int>(kLastActionKind); ++kind) {
    for (const auto &[a, b, c] :
         {std::array{0, 0, 0}, std::array{-1, 5, 12}, std::array{INT_MIN, INT_MAX, kUnknownCard}}) {
      const Action action{static_cast<Kind>(kind), a, b, c};
      const std::string bytes = encodeAction(action);
      EXPECT_EQ(bytes.size(), kActionBytes);
      EXPECT_EQ(decodeAction(bytes), action) << Game::writeAction(action);
    }
  }
}

TEST(MoveCodecTest, TheBytesAreFieldByFieldLittleEndian) {
  const std::string bytes = encodeAction({Kind::Move, 2, -1, 0x01020304});
  const std::string kind(1, static_cast<char>(Kind::Move));
  const std::string a{2, 0, 0, 0}, b(4, '\xff'), c{4, 3, 2, 1}; // (b: -1)
  EXPECT_EQ(bytes, kind + a + b + c);
}

TEST(MoveCodecTest, ANumberedMoveRoundTrips) {
  const NumberedMove move{
      .number = 70000, .action = {Kind::KeepContract, kUnknownCard}, .checksum = 0xdeadbeef};
  const std::string bytes = encodeMove(move);
  EXPECT_EQ(bytes.size(), kNumberedMoveBytes);
  EXPECT_EQ(bytes.size(), 21u);
  EXPECT_EQ(decodeMove(bytes), move);
}

TEST(MoveCodecTest, WhatIsntAMoveIsRefused) {
  const std::string action = encodeAction({Kind::Roll, 3, 4});
  EXPECT_FALSE(decodeAction(action.substr(0, 12)));
  EXPECT_FALSE(decodeAction(action + '\0'));
  std::string unknownKind = action;
  unknownKind[0] = static_cast<char>(static_cast<int>(kLastActionKind) + 1);
  EXPECT_FALSE(decodeAction(unknownKind));
  const std::string move = encodeMove({.number = 1, .action = {Kind::Roll, 3, 4}});
  EXPECT_FALSE(decodeMove(move.substr(1)));
  std::string badKind = move;
  badKind[4] = static_cast<char>(0xff);
  EXPECT_FALSE(decodeMove(badKind));
}

// A new kind of action changes what every device must understand: it comes
// with a new rules version (and these numbers with it)
TEST(MoveCodecTest, ANewKindOfActionNeedsANewRulesVersion) {
  EXPECT_EQ(Game::kRulesVersion, 1);
  EXPECT_EQ(static_cast<int>(kLastActionKind), 31);
  EXPECT_EQ(Game::readAction(Game::writeAction({kLastActionKind, 2})),
            (Action{kLastActionKind, 2}));
}

TEST(MoveCodecTest, AnotherRulesVersionIsRefusedWithAReason) {
  EXPECT_FALSE(versionMismatch(Game::kRulesVersion));
  EXPECT_EQ(versionMismatch(Game::kRulesVersion + 1),
            std::string("another version of Cosmic Hex (update both)"));
}

} // namespace
} // namespace CosmicHex
