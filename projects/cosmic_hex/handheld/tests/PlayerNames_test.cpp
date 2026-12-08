// Names at the table: the person's own (or "You"), the bots' stars, all
// different, the same for the same seed
#include <CosmicHex/Handheld/PlayerNames.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <set>
#include <string>

using CosmicHex::Handheld::PlayerNames;
using CosmicHex::Handheld::Seating;

TEST(PlayerNamesTest, YoursAndTheBotsAllDifferent) {
  const PlayerNames names = PlayerNames::forGame(4, 0, "Vega", 7);
  EXPECT_EQ(names[0], "Vega");
  std::set<std::string> all;
  for (int p = 0; p < 4; ++p) {
    EXPECT_FALSE(names[p].empty());
    all.insert(names[p]);
  }
  EXPECT_EQ(all.size(), 4u); // (no bot took "Vega")
  EXPECT_EQ(PlayerNames::forGame(4, 0, "", 7)[0], "You");
  EXPECT_EQ(PlayerNames::forGame(4, -1, "", 7)[0], PlayerNames::forGame(4, -1, "", 7)[0]);
  EXPECT_EQ(names.upperOf(0), "VEGA");
  EXPECT_EQ(PlayerNames::forGame(2, 0, "Bartholomew", 1).shortOf(0), "Barthol");
  EXPECT_EQ(names[9], "");
}

// Each row of the points bars by the fewest letters that tell the players
// apart; the person's seat, and the names as the rules' words take them
TEST(PlayerNamesTest, InitialsTellThePlayersApart) {
  for (std::uint64_t seed = 1; seed < 40; ++seed) {
    const PlayerNames names = PlayerNames::forGame(4, 0, "Jo", seed);
    std::set<std::string> all;
    for (int p = 0; p < 4; ++p) {
      const std::string initials = names.initialsOf(p);
      ASSERT_FALSE(initials.empty());
      EXPECT_EQ(names.upperOf(p).substr(0, initials.size()), initials);
      all.insert(initials);
    }
    EXPECT_EQ(all.size(), 4u) << "seed " << seed;
  }
}

TEST(PlayerNamesTest, TwoNamesStartingAlikeTakeMoreLetters) {
  // (Atlas and Altair are both stars; with "Al" playing, Altair needs three)
  for (std::uint64_t seed = 1; seed < 200; ++seed) {
    const PlayerNames names = PlayerNames::forGame(4, 0, "Al", seed);
    for (int p = 1; p < 4; ++p) {
      if (names[p] == "Altair") {
        EXPECT_EQ(names.initialsOf(p), "ALT");
      }
    }
    EXPECT_TRUE(names.initialsOf(0) == "AL" || names.initialsOf(0) == "A");
  }
  EXPECT_EQ(PlayerNames::forGame(4, 0, "", 3).initialsOf(0), "Y");
}

TEST(PlayerNamesTest, TheCastNamesThePersonYou) {
  const PlayerNames playing = PlayerNames::forGame(4, 0, "Jo", 7);
  EXPECT_EQ(playing.person(), 0);
  const CosmicHex::Cast cast = playing.cast();
  EXPECT_EQ(cast.you, 0);
  EXPECT_EQ(cast.nameOf(0), "You");
  EXPECT_EQ(cast.nameOf(2), playing[2]);
  const PlayerNames watching = PlayerNames::forGame(4, -1, "", 7);
  EXPECT_EQ(watching.person(), -1);
  EXPECT_EQ(watching.cast().nameOf(0), watching[0]);
}

// People sharing the console (pass-and-play): each as named, or by their
// seat's colour; the bots' stars never a person's name; "you" whoever
// holds the console, and the moves' words naming everyone (they're seen
// by all of them, a stolen card's kind unsaid)
TEST(PlayerNamesTest, PeopleSharingTheConsole) {
  const PlayerNames names = PlayerNames::forGame(Seating::of(4, {"Vega", "", "Lyra"}), 7);
  EXPECT_EQ(names[0], "Vega");
  EXPECT_EQ(names[1], "Blue");
  EXPECT_EQ(names[2], "Lyra");
  EXPECT_NE(names[3], "Vega");
  EXPECT_NE(names[3], "Lyra");
  EXPECT_TRUE(names.isPerson(1));
  EXPECT_FALSE(names.isPerson(3));
  EXPECT_TRUE(names.shared());
  EXPECT_EQ(names.person(), 0); // (the first holds it at first)
  PlayerNames passed = names;
  passed.setPerson(2);
  EXPECT_EQ(passed.person(), 2);
  passed.setPerson(3); // (a bot never holds it)
  EXPECT_EQ(passed.person(), -1);
  const CosmicHex::Cast cast = names.cast();
  EXPECT_EQ(cast.you, -1);
  EXPECT_FALSE(cast.onlookers);
  EXPECT_EQ(names.winLine({2}), "Lyra wins!");
  EXPECT_TRUE(PlayerNames::sameName("lyra", "LYRA"));
  EXPECT_EQ(PlayerNames::seatName(3), "Yellow");
  // (one person alone, unnamed: "You", as ever)
  EXPECT_EQ(PlayerNames::forGame(Seating::of(4, {""}), 7)[0], "You");
}

// Who won, in words, as the cast names them: one winner, you or a bot; a
// tie on points shared (the rules': no tie-break), you among them or not
TEST(PlayerNamesTest, WhoWonInWords) {
  const PlayerNames names = PlayerNames::forGame(4, 0, "James", 3);
  EXPECT_EQ(names.winLine({0}), "You win!");
  EXPECT_EQ(names.winLine({2}), names[2] + " wins!");
  EXPECT_EQ(names.winLine({1, 0}), "You share the win with " + names[1] + "!");
  EXPECT_EQ(names.winLine({1, 3}), names[1] + " and " + names[3] + " share the win!");
  EXPECT_EQ(names.winLine({}), "");
  const PlayerNames watching = PlayerNames::forGame(4, -1, "", 3); // (no "you")
  EXPECT_EQ(watching.winLine({0}), watching[0] + " wins!");
  EXPECT_EQ(watching.winLine({1, 2, 3}),
            watching[1] + ", " + watching[2] + " and " + watching[3] + " share the win!");
}

// A table between devices: the host's names in the roll's order, the people
// each on their own device (not sharing this one), this device's "you"
TEST(PlayerNamesTest, ATableBetweenDevices) {
  const PlayerNames names =
      PlayerNames::ofTable(4, {"Lee", "Orion", "James", "Vega"}, {true, false, true, true}, 2);
  EXPECT_EQ(names[1], "Orion");
  EXPECT_TRUE(names.isPerson(0));
  EXPECT_FALSE(names.isPerson(1));
  EXPECT_EQ(names.person(), 2);
  EXPECT_FALSE(names.shared());
  const CosmicHex::Cast cast = names.cast();
  EXPECT_EQ(cast.you, 2);
  EXPECT_FALSE(cast.onlookers); // (the others' cards theirs alone)
  EXPECT_EQ(names.winLine({2}), "You win!");
}
