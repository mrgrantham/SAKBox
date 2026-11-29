// Short whole games played by the buttons alone (ScriptedGame's
// buttonsOnly: the scripted player never taps; the D-pad takes the board's
// pointer to a ship, a marked place or a button and A chooses it, as
// BoardFocus steps): every game ends by the win, with no tap, no stall and
// no show cut short, and between them the player makes every kind of move
// a game asks of a person (the user's: the board couldn't be played
// without the stylus)
#include "ScriptedRuns.hpp"

#include <CosmicHex/Handheld/Tips.hpp>
#include <CosmicHex/Rules.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <set>
#include <string>
#include <vector>

using namespace CosmicHex;
using namespace CosmicHex::Handheld;
using namespace CosmicHex::Handheld::Testing;
using Kind = Action::Kind;

namespace {

class ButtonsOnlyTest : public testing::Test {
protected:
  static constexpr std::uint64_t kFirstSeed = 1;
  static constexpr int kSeeds = 12;

  static void SetUpTestSuite() {
    runs_ = playAll(shortGames(kFirstSeed, kSeeds, {.buttonsOnly = true}));
  }
  static void TearDownTestSuite() { runs_.clear(); }

  static std::vector<PlayedGame> runs_;
};

std::vector<PlayedGame> ButtonsOnlyTest::runs_;

} // namespace

TEST_F(ButtonsOnlyTest, EachGameEndsByTheWinWithNoTapAndNoStall) {
  for (const PlayedGame &run : runs_) {
    EXPECT_EQ(endedByTheWin(*run.game), "") << nameOf(run.settings);
    EXPECT_EQ(run.game->taps(), 0) << nameOf(run.settings);
    EXPECT_EQ(run.game->stalls(), 0) << nameOf(run.settings);
    // (the first-time tips met, and closed by A)
    EXPECT_TRUE(run.game->shows().tips().seen(Tip::Roll)) << nameOf(run.settings);
    EXPECT_GT(run.game->inputs(), 20) << nameOf(run.settings);
  }
}

TEST_F(ButtonsOnlyTest, NoShowIsCutShortUnasked) {
  for (const PlayedGame &run : runs_)
    EXPECT_EQ(unasked(*run.game), "") << nameOf(run.settings);
}

// Every kind of move a person makes on the board and its screens, made
// by the buttons in one game or another: the start's colony and ship, the
// home's pay, builds of each kind, a ship moved, the blockade moved, a card
// bought and one kept, a trade with the bank, offers answered, the turn
// ended
TEST_F(ButtonsOnlyTest, EveryKindOfMoveIsMadeByTheButtons) {
  std::set<Kind> made;
  for (const PlayedGame &run : runs_)
    for (const TableGame::Played &played : run.game->table().played())
      if (played.player == 0)
        made.insert(played.action.kind);
  std::string kinds;
  for (const Kind kind : made)
    kinds += std::to_string(static_cast<int>(kind)) + " ";
  for (const Kind kind : {Kind::PlaceColony, Kind::PlaceShip, Kind::ChooseHome, Kind::BuildShip,
                          Kind::BuildColony, Kind::Move, Kind::MoveBlockade, Kind::BuyContract,
                          Kind::KeepContract, Kind::Trade, Kind::EndTurn})
    EXPECT_TRUE(made.contains(kind))
        << "never made: " << static_cast<int>(kind) << " (made: " << kinds << ")";
}
