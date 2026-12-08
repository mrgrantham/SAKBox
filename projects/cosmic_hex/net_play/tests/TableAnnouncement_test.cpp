// A table announced on the local network: its bytes and back, what a
// joiner's screens list from it (another rules version marked, a full
// table full), and announcements that aren't one ignored (another format,
// cut short, bytes over, impossible counts, a name with control
// characters, a code that isn't one)
#include <CosmicHex/NetPlay/TableAnnouncement.hpp>

#include <gtest/gtest.h>

#include <string>

using namespace CosmicHex;
using namespace CosmicHex::NetPlay;

namespace {
const TableAnnouncement kLee{.host = "Lee", .people = 2, .players = 4};
} // namespace

TEST(TableAnnouncementTest, ItsBytesAndBack) {
  EXPECT_EQ(decodeAnnouncement(encode(kLee)), kLee);
  TableAnnouncement withCode = kLee;
  withCode.code = "K7QM";
  EXPECT_EQ(decodeAnnouncement(encode(withCode)), withCode);
  TableAnnouncement older = kLee;
  older.rulesVersion = Game::kRulesVersion - 1;
  EXPECT_EQ(decodeAnnouncement(encode(older)), older);
  // (a long name cut to the longest; a code that isn't one left out)
  TableAnnouncement longName = kLee;
  longName.host = "Bartholomew Montgomery";
  longName.code = "k7";
  const auto back = decodeAnnouncement(encode(longName));
  ASSERT_TRUE(back);
  EXPECT_EQ(back->host, "Bartholomew Mont");
  EXPECT_EQ(back->code, "");
  // Small: well inside a beacon's details
  EXPECT_LE(encode(longName).size(), 32u);
}

TEST(TableAnnouncementTest, WhatTheScreensList) {
  const Handheld::TableNearby table = tableNearby(kLee, "192.168.4.45", 5007, 9);
  EXPECT_EQ(table.address, "192.168.4.45");
  EXPECT_EQ(table.port, 5007);
  EXPECT_EQ(table.id, 9u);
  EXPECT_EQ(table.host, "Lee");
  EXPECT_EQ(table.people, 2);
  EXPECT_EQ(table.players, 4);
  EXPECT_TRUE(table.sameRules);
  EXPECT_TRUE(table.canJoin());
  TableAnnouncement other = kLee;
  other.rulesVersion = Game::kRulesVersion + 1;
  EXPECT_FALSE(tableNearby(other, "a", 1, 1).sameRules);
  EXPECT_FALSE(tableNearby(other, "a", 1, 1).canJoin());
  TableAnnouncement full = kLee;
  full.people = 4;
  EXPECT_TRUE(tableNearby(full, "a", 1, 1).full());
  EXPECT_FALSE(tableNearby(full, "a", 1, 1).canJoin());
}

TEST(TableAnnouncementTest, WhatIsNotOneIsIgnored) {
  const std::string bytes = encode(kLee);
  for (std::size_t size = 0; size < bytes.size(); ++size)
    EXPECT_FALSE(decodeAnnouncement(bytes.substr(0, size))) << size;
  EXPECT_FALSE(decodeAnnouncement(bytes + "x"));
  std::string other = bytes;
  other[0] = 2; // (another format)
  EXPECT_FALSE(decodeAnnouncement(other));
  // Counts no table has
  for (const auto &[people, players] :
       {std::pair{0, 4}, std::pair{5, 4}, std::pair{1, 1}, std::pair{1, 5}, std::pair{255, 255}}) {
    TableAnnouncement odd = kLee;
    odd.people = static_cast<std::uint8_t>(people);
    odd.players = static_cast<std::uint8_t>(players);
    EXPECT_FALSE(decodeAnnouncement(encode(odd))) << people << " of " << players;
  }
  // A name with a control character, or longer than any
  other = bytes;
  other[8] = '\n';
  EXPECT_FALSE(decodeAnnouncement(other));
  other = bytes;
  other[7] = static_cast<char>(kLongestHostName + 1);
  EXPECT_FALSE(decodeAnnouncement(other + std::string(kLongestHostName, 'a')));
  // A code that isn't one
  other = bytes;
  other.back() = 4;
  EXPECT_FALSE(decodeAnnouncement(other + "k7q!"));
  EXPECT_TRUE(decodeAnnouncement(other + "K7QM"));
}
