// A networked game's messages through their bytes and back, each exactly;
// the bytes of a move's intent pinned; bytes that aren't a message refused;
// every message's name on the bridge its own
#include <CosmicHex/NetPlay/TableWire.hpp>

#include <gtest/gtest.h>

#include <set>
#include <string>

using namespace CosmicHex;
using namespace CosmicHex::NetPlay;

namespace {

template <typename T> void expectRoundTrip(const T &message) {
  const std::string bytes = encode(message);
  const std::optional<T> back = decode<T>(bytes);
  ASSERT_TRUE(back.has_value()) << wireName<T>();
  EXPECT_EQ(*back, message) << wireName<T>();
  // (one byte short, or one over: not one)
  if (!bytes.empty()) {
    EXPECT_FALSE(decode<T>(bytes.substr(0, bytes.size() - 1)).has_value()) << wireName<T>();
  }
  EXPECT_FALSE(decode<T>(bytes + "x").has_value()) << wireName<T>();
}

const Action kMove{.kind = Action::Kind::OfferTrade, .a = 0x11, .b = -1, .c = 70000};

} // namespace

TEST(TableWireTest, EveryMessageCrossesExactly) {
  expectRoundTrip(Hello{.rulesVersion = Game::kRulesVersion, .name = "Vega"});
  expectRoundTrip(Hello{.rulesVersion = -3, .name = ""});
  expectRoundTrip(Hello{.name = "Vega", .token = 0xfedcba9876543210u});
  expectRoundTrip(Intent{.after = 412, .action = kMove});
  expectRoundTrip(Shown{.upTo = 0xfffffffeu});
  expectRoundTrip(Start{.you = 2,
                        .players = 4,
                        .first = 0,
                        .settings = "settings win=8 trading=1",
                        .names = {"Vega", "Lyra", "James", "Lee 2"},
                        .people = 0b1100,
                        .orderRolls = {{5, 5, 2, 1}, {6, 3, 0, 0}},
                        .checksum = 0xdeadbeef,
                        .botAfterSeconds = 60,
                        .token = 0x0123456789abcdefu});
  expectRoundTrip(LobbyState{
      .players = 3, .board = "T5", .botAfterSeconds = 30, .people = {"James", "Lee"}, .you = 0});
  expectRoundTrip(Move{.number = 7, .action = kMove, .checksum = 99});
  expectRoundTrip(Refused{.after = 3, .action = kMove, .why = "not your move"});
  expectRoundTrip(NotSeated{.why = "another version of Cosmic Hex (update both)"});
  expectRoundTrip(MovesLog{.moves = {{1, kMove, 5}, {2, {.kind = Action::Kind::EndTurn}, 6}}});
  expectRoundTrip(MovesLog{});
  expectRoundTrip(Status{.waitingFor = 0b0100, .botsFor = 0b0010});
  expectRoundTrip(GameOver{.log = std::string(70000, 'a')}); // (longer than a name's length)
  EXPECT_TRUE(decode<CatchUp>(encode(CatchUp{})).has_value());
  EXPECT_FALSE(decode<CatchUp>("x").has_value());
}

// An intent is its number (4 bytes, little-endian) and the move's 13
TEST(TableWireTest, AnIntentsBytesArePinned) {
  const std::string bytes = encode(Intent{.after = 0x01020304, .action = kMove});
  ASSERT_EQ(bytes.size(), 4 + kActionBytes);
  EXPECT_EQ(bytes.substr(0, 4), std::string("\x04\x03\x02\x01", 4));
  EXPECT_EQ(bytes.substr(4), encodeAction(kMove));
  EXPECT_EQ(encode(Shown{.upTo = 1}).size(), 4u);
  EXPECT_EQ(encode(Move{}).size(), kNumberedMoveBytes);
}

// A hello from a device that's been in no game here is the first version's: its
// number, then its person's name. A host on that version, which reads no
// other, can still say it's another version; any longer, it heard nothing
TEST(TableWireTest, AHelloWithNoTokenIsAsItEverWas) {
  EXPECT_EQ(encode(Hello{.rulesVersion = 2, .name = "Ada"}), std::string("\x02\0\0\0\x03\0Ada", 9));
  EXPECT_EQ(encode(Hello{.rulesVersion = 2, .name = "Ada", .token = 0x0102}),
            std::string("\x02\0\0\0\x03\0Ada\x02\x01\0\0\0\0\0\0", 17));
}

// A move that isn't one (a kind past the last) isn't an intent either
TEST(TableWireTest, BytesThatArentAMessageAreRefused) {
  std::string bytes = encode(Intent{.after = 1, .action = kMove});
  bytes[4] = static_cast<char>(static_cast<int>(kLastActionKind) + 1);
  EXPECT_FALSE(decode<Intent>(bytes).has_value());
  EXPECT_FALSE(decode<Start>("").has_value());
  EXPECT_FALSE(decode<MovesLog>(std::string("\x02\0\0\0", 4) + encodeMove({})).has_value());
}

TEST(TableWireTest, EachMessageHasANameOfItsOwn) {
  const std::set<std::string_view> names{
      wireName<Hello>(),    wireName<Intent>(), wireName<Shown>(),    wireName<CatchUp>(),
      wireName<Start>(),    wireName<Move>(),   wireName<Refused>(),  wireName<NotSeated>(),
      wireName<MovesLog>(), wireName<Status>(), wireName<GameOver>(), wireName<LobbyState>()};
  EXPECT_EQ(names.size(), 12u);
}
