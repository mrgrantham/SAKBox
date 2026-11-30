// The simulator's defaults play the rules as agreed: the batch's settings
// for R3 with no options changed are the rules library's agreedRules()
#include "../../simulate/Batch.hpp"

#include <CosmicHex/Rules.hpp>

#include <gtest/gtest.h>

#include <algorithm>

#include <fstream>
#include <string>

using namespace CosmicHex;

TEST(AgreedRulesTest, TheSimulatorsDefaultsAreTheAgreedRules) {
  Batch::Options options;
  options.layout = "R3";
  options.layoutsFile = "projects/cosmic_hex/layouts/layouts.txt";
  ASSERT_FALSE(Batch::readLayout(options).has_value());
  const Settings simulated = Batch::settingsFor(options);
  const Settings agreed = agreedRules(boardR3());
  EXPECT_TRUE(simulated == agreed);
  // (a readable difference, if not: the settings' line of a new game's state)
  const auto settingsLine = [](const Settings &settings) {
    const std::string text = Game::writeState(newGame(4, settings));
    const std::size_t at = text.find("settings ");
    return text.substr(at, text.find('\n', at) - at);
  };
  EXPECT_EQ(settingsLine(simulated), settingsLine(agreed));
}

// Three players: 10 points to win, the same in both
TEST(AgreedRulesTest, ThreePlayersPlayToTen) {
  Batch::Options options;
  options.players = 3;
  EXPECT_EQ(Batch::settingsFor(options).winPoints, kThreePlayerWinPoints);
  EXPECT_EQ(agreedRules(boardChoices(3).front().board, 3).winPoints, kThreePlayerWinPoints);
  EXPECT_EQ(agreedRules(boardR3()).winPoints, 12);
}

// Three players on a three-home board, four on a four-home one: the
// simulator refuses a layout whose homes don't fit its players, saying why
TEST(AgreedRulesTest, TheSimulatorRefusesABoardForOtherPlayers) {
  const auto problemWith = [](const std::string &layout, int players) {
    Batch::Options options;
    options.layout = layout;
    options.players = players;
    options.layoutsFile = "projects/cosmic_hex/layouts/layouts.txt";
    EXPECT_FALSE(Batch::readLayout(options).has_value()) << layout;
    return Batch::boardProblem(options);
  };
  EXPECT_FALSE(problemWith("R3", 4).has_value());
  EXPECT_FALSE(problemWith("R3", 2).has_value()); // (the opposite pair)
  EXPECT_FALSE(problemWith("T4", 3).has_value());
  EXPECT_FALSE(problemWith("T5", 3).has_value());
  const auto fourHomesForThree = problemWith("R3", 3);
  ASSERT_TRUE(fourHomesForThree.has_value());
  EXPECT_EQ(*fourHomesForThree, "layout R3: a board with 4 homes isn't for 3 players: they play on "
                                "one with 3 (T4, T5)");
  const auto threeHomesForFour = problemWith("T4", 4);
  ASSERT_TRUE(threeHomesForFour.has_value());
  EXPECT_NE(threeHomesForFour->find("isn't for 4 players"), std::string::npos);
  // The usual homes (none named) are spread for any count
  Batch::Options usual;
  usual.players = 3;
  EXPECT_FALSE(Batch::boardProblem(usual).has_value());
  usual.homes = boardR3().homes; // (--homes, no layout)
  ASSERT_TRUE(Batch::boardProblem(usual).has_value());
  EXPECT_TRUE(Batch::boardProblem(usual)->starts_with("--homes: "));
}

// The boards a game offers are the layouts file's, R3 first and equal to
// boardR3()
TEST(AgreedRulesTest, TheBoardChoicesAreTheLayoutsFiles) {
  const auto choices = boardChoices();
  ASSERT_FALSE(choices.empty());
  EXPECT_EQ(choices.front().name, "R3");
  EXPECT_TRUE(choices.front().board == boardR3());
  // Three players: T4 first (the default), then T5; three homes each, and
  // every board for four (and two) four homes
  const auto three = boardChoices(3);
  ASSERT_EQ(three.size(), 2u);
  EXPECT_EQ(three.front().name, "T4");
  for (const NamedBoard &choice : three) {
    EXPECT_EQ(choice.board.homes.size(), 3u) << choice.name;
  }
  for (const NamedBoard &choice : choices) {
    EXPECT_EQ(choice.board.homes.size(), 4u) << choice.name;
  }
  EXPECT_EQ(boardChoices(2).size(), choices.size()); // (two: a four-home board's opposite pair)
  // The four-cluster boards are offered too, each saying its games run
  // longer (the user's); the others say nothing
  for (const NamedBoard &choice : choices) {
    const bool fours = choice.name.starts_with("FR") || choice.name.starts_with("FS");
    EXPECT_EQ(choice.note.empty(), !fours) << choice.name;
  }
  EXPECT_EQ(std::ranges::count_if(choices, [](const NamedBoard &c) { return !c.note.empty(); }), 3);
  std::vector<NamedBoard> all = choices;
  all.insert(all.end(), three.begin(), three.end());
  for (const NamedBoard &choice : all) {
    std::ifstream file("projects/cosmic_hex/layouts/layouts.txt");
    std::optional<Board> fromFile;
    for (std::string line; std::getline(file, line);) {
      if (line.starts_with(choice.name + " "))
        fromFile = boardFromLine(line);
    }
    // (equal to the choice's board, and found: an empty optional never is)
    EXPECT_TRUE(fromFile == choice.board) << choice.name;
  }
}
