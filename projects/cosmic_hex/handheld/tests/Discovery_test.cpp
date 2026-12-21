// A tile turned over shown big: which tiles, their words, and the show's
// timeline (the bottom screen's tile only after the top's is back in place)
#include <CosmicHex/Handheld/Discovery.hpp>
#include <CosmicHex/Handheld/GameWords.hpp>

#include <gtest/gtest.h>

using namespace CosmicHex;
using namespace CosmicHex::Handheld;

TEST(DiscoveryTest, APlanetTurnedOverWithItsWords) {
  const State before = newGame(4, agreedRules(boardR3()));
  State after = before;
  std::size_t i = 0;
  while (i < after.planets.size() && (after.planets[i].flipped || after.planets[i].homeOf >= 0))
    ++i;
  ASSERT_LT(i, after.planets.size());
  after.planets[i].flipped = true;
  after.planets[i].kind = PlanetKind::GasGiant;
  after.planets[i].number = 6;
  const auto found = Discovery::between(before, after);
  ASSERT_EQ(found.size(), 1u);
  EXPECT_TRUE(found[0].planet);
  EXPECT_EQ(found[0].hex, after.planets[i].hex);
  EXPECT_EQ(found[0].face, Art::Face::PlanetFuel);
  EXPECT_EQ(found[0].number, 6);
  EXPECT_EQ(found[0].name, "Gas giant");
  EXPECT_EQ(found[0].gives, "Fuel on a 6");
  EXPECT_TRUE(Discovery::between(after, after).empty());
}

// Another's find (a bot's; every find, watching), lighter: the same show,
// every part in its order at its own times, in about half the time (three
// in a turn took 11.7 s), the name still read a while; smaller, the board
// dimmed less
TEST(DiscoveryTest, AnothersFindIsLighter) {
  using Discovery::kBots;
  using Discovery::kYours;
  EXPECT_LT(kBots.seconds(), 0.6f * kYours.seconds());
  EXPECT_GE(kBots.wordsIn + kBots.hold, 0.75f);
  EXPECT_LT(kBots.size, 1);
  EXPECT_GT(kBots.size, 0.5f);
  EXPECT_LT(kBots.dim, 1);
  EXPECT_GT(kBots.dim, 0);
  const auto at = [](float seconds) { return Discovery::at(seconds, kBots); };
  EXPECT_LT(at(kBots.liftsOff() / 2).up, 0); // (the wind-up's dip)
  EXPECT_GT(at(kBots.up / 2).up, 0);
  EXPECT_FLOAT_EQ(at(kBots.up / 2).turn, 0);
  EXPECT_NEAR(at(kBots.up + kBots.turn).turn, 1, 1e-5);
  EXPECT_NEAR(at(kBots.toWords()).named, 1, 1e-5);
  EXPECT_FLOAT_EQ(at(kBots.toDown() - 0.01f).down, 0);
  EXPECT_GT(at(kBots.toDown() + 0.05f).down, 0);
  EXPECT_FALSE(at(kBots.seconds() - 0.01f).done);
  EXPECT_TRUE(at(kBots.seconds()).done);
  // (yours as they were)
  EXPECT_FLOAT_EQ(kYours.seconds(), Discovery::kSeconds);
  EXPECT_FLOAT_EQ(Discovery::at(1.0f).turn, Discovery::at(1.0f, kYours).turn);
}

TEST(DiscoveryTest, AFindTurnedOver) {
  const State before = newGame(4, agreedRules(boardR3()));
  ASSERT_FALSE(before.zone.empty());
  State after = before;
  after.zone[0].flipped = true;
  after.zone[0].find = Find::Ruins;
  const auto found = Discovery::between(before, after);
  ASSERT_EQ(found.size(), 1u);
  EXPECT_FALSE(found[0].planet);
  EXPECT_EQ(found[0].number, 0);
  EXPECT_EQ(found[0].name, "Ancient ruins");
  EXPECT_EQ(found[0].gives, "+" + std::to_string(after.settings.ruinsBadges + 1) + " badges");
}

// The parts in order: lifted, turned, the token dropped, held, back down
// flat; only then does the bottom screen's tile fade in
TEST(DiscoveryTest, TheBottomScreenWaitsForTheTop) {
  using namespace Discovery;
  EXPECT_FLOAT_EQ(at(0).lifted(), 0);
  EXPECT_FLOAT_EQ(at(kSecondsUp).lifted(), 1);
  EXPECT_FLOAT_EQ(at(kSecondsUp).turn, 0); // (face down while it lifts)
  EXPECT_FLOAT_EQ(at(kSecondsUp + kSecondsTurn).turn, 1);
  EXPECT_FLOAT_EQ(at(kSecondsUp + kSecondsTurn).chip, 0);
  const float downEnds = kSeconds - kSecondsFade;
  EXPECT_FLOAT_EQ(at(downEnds - kSecondsDown).lifted(), 1);
  for (float s = 0; s < downEnds; s += 0.05f) {
    EXPECT_FLOAT_EQ(at(s).fade, 0) << s;
  }
  EXPECT_NEAR(at(downEnds).lifted(), 0, 1e-5f); // (flat in its place)
  EXPECT_GT(at(downEnds + kSecondsFade / 2).fade, 0);
  EXPECT_FLOAT_EQ(at(kSeconds).fade, 1);
  EXPECT_FALSE(at(kSeconds - 0.01f).done);
  EXPECT_TRUE(at(kSeconds).done);
}

// The game's names in one table, matching its enumerations' order
TEST(DiscoveryTest, TheGamesWordsMatchItsThings) {
  using namespace CosmicHex::Handheld;
  EXPECT_EQ(GameWords::of(Resource::Minerals), "Minerals");
  EXPECT_EQ(GameWords::of(Resource::Crystals), "Crystals");
  EXPECT_EQ(GameWords::of(PlanetKind::GasGiant), "Gas giant");
  EXPECT_EQ(GameWords::of(PlanetKind::Moon), "Barren moon");
  EXPECT_EQ(GameWords::of(Find::AlienStation), "Alien outpost");
  EXPECT_EQ(GameWords::kFindNames.size(), static_cast<std::size_t>(kFinds));
}

// The whimsy (docs/research/animation-whimsy.md): the tile dips into the
// board a touch before it lifts (a wind-up), and sinks a touch past its
// place as it lands, then settles (follow-through)
TEST(DiscoveryTest, AWindUpBeforeAndASettleAfter) {
  using namespace Discovery;
  float lowestUp = 0;
  for (float s = 0; s < kSecondsUp; s += 0.01f)
    lowestUp = std::min(lowestUp, at(s).lifted());
  EXPECT_LT(lowestUp, -0.03f);
  const float downFrom = kSeconds - kSecondsFade - kSecondsDown;
  float lowestDown = 1;
  for (float s = downFrom; s < downFrom + kSecondsDown; s += 0.01f)
    lowestDown = std::min(lowestDown, at(s).lifted());
  EXPECT_LT(lowestDown, 0); // (past its place)
  EXPECT_GT(lowestDown, -0.15f);
  EXPECT_TRUE(at(downFrom + kSecondsDown).back);
}
