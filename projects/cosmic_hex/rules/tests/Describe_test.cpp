// Moves in words: players named as the caller's Cast says (the consoles'
// star names, "You" for the person playing, the verb agreeing), by seat
// without one; a steal's card named only to the two players; a bank
// trade's count
#include "TestGames.hpp"

#include <CosmicHex/Describe.hpp>

#include <gtest/gtest.h>

using namespace CosmicHex;

namespace {

Cast stars(int you = -1) { return {.names = {"Juno", "Vega", "Lyra", "Orion"}, .you = you}; }

Action move(Action::Kind kind, int a = 0, int b = 0, int c = -1) { return {kind, a, b, c}; }

} // namespace

// A turn's deeds in a few words each, for its player's line in the turn log
TEST(DescribeTest, DeedsAreTheTurnsPlayersInAFewWords) {
  const State state = TestGames::cornersAtMain(); // (player 0's turn)
  EXPECT_EQ(deedOf(state, move(Action::Kind::Settle), stars()), "built a station");
  EXPECT_EQ(deedOf(state, move(Action::Kind::BuildShip), stars()), "built a ship");
  EXPECT_EQ(deedOf(state, move(Action::Kind::MoveBlockade, 0, 2), stars()),
            "moved the blockade and stole from Lyra");
  EXPECT_EQ(deedOf(state, move(Action::Kind::MoveBlockade, 0, 1), stars(1)),
            "moved the blockade and stole from you");
  // (a bank trade at the player's rate)
  EXPECT_EQ(deedOf(state, move(Action::Kind::Trade, 2, 3), stars()),
            "traded " + std::to_string(tradeRateOf(state, 0)) + " fuel for 1 water");
  // (what a line leaves out)
  EXPECT_EQ(deedOf(state, move(Action::Kind::EndTurn), stars()), "");
  EXPECT_EQ(deedOf(state, move(Action::Kind::ChooseHome, 1), stars()), "");
  EXPECT_EQ(deedOf(state, move(Action::Kind::OfferTrade, 1, 2, 3), stars()), "");
}

// A trade between players is the turn's player's deal, whoever takes it:
// an offer taken, or a counter-offer
TEST(DescribeTest, ATradeTakenIsTheOfferersDeal) {
  State state = TestGames::cornersAtMain();
  Resources give{}, get{};
  give[1] = 2; // (2 food for 1 crystals, to Vega)
  get[4] = 1;
  state.phase = Phase::TradeReply;
  state.offer = {.give = bundleOf(give), .get = bundleOf(get), .to = 1, .replier = 1};
  // (Vega's answer, but Juno's deal)
  EXPECT_EQ(deedOf(state, move(Action::Kind::AcceptTrade), stars()),
            "traded 2 food for 1 crystals with Vega");
  EXPECT_EQ(deedOf(state, move(Action::Kind::DeclineTrade), stars()), "");
  // (Vega's counter: 1 minerals for the 2 food; Juno takes it)
  Resources counterGive{};
  counterGive[0] = 1;
  state.phase = Phase::TradeCounter;
  state.offer.counterGive = bundleOf(counterGive);
  state.offer.counterGet = bundleOf(give);
  EXPECT_EQ(deedOf(state, move(Action::Kind::AcceptTrade), stars()),
            "traded 2 food for 1 minerals with Vega");
}

TEST(DescribeTest, PlayersAreNamedAsTheCastSays) {
  const State state = TestGames::cornersAtMain(); // (player 0's turn)
  EXPECT_EQ(describe(state, move(Action::Kind::Settle), stars()), "Juno builds a station.");
  EXPECT_EQ(describe(state, move(Action::Kind::MoveBlockade, 0, 2), stars()),
            "Juno moves the blockade and steals from Lyra.");
  EXPECT_EQ(describe(state, move(Action::Kind::OfferTrade, 1, 2, 3), stars()).substr(0, 11),
            "Juno offers");
  EXPECT_TRUE(
      describe(state, move(Action::Kind::OfferTrade, 1, 2, 3), stars()).ends_with(" to Orion."));
}

// (the regression: every move was told by seat number, which nothing else
// on the screens shows)
TEST(DescribeTest, WithoutACastPlayersAreSeats) {
  const State state = TestGames::cornersAtMain();
  EXPECT_EQ(describe(state, move(Action::Kind::Settle)), "Player 1 builds a station.");
  EXPECT_EQ(describe(state, move(Action::Kind::MoveBlockade, 0, 2)),
            "Player 1 moves the blockade and steals from Player 3.");
  // (a name left empty: its seat)
  Cast some = stars();
  some.names[0].clear();
  EXPECT_EQ(describe(state, move(Action::Kind::BuildShip), some), "Player 1 builds a ship.");
}

TEST(DescribeTest, ThePersonIsYouAndTheVerbAgrees) {
  const State state = TestGames::cornersAtMain();
  EXPECT_EQ(describe(state, move(Action::Kind::Settle), stars(0)), "You build a station.");
  EXPECT_EQ(describe(state, move(Action::Kind::EndTurn), stars(0)), "You end your turn.");
  EXPECT_EQ(describe(state, move(Action::Kind::EndTrading), stars(0)), "You are done trading.");
  EXPECT_EQ(describe(state, move(Action::Kind::EndTurn), stars()), "Juno ends their turn.");
  // (you as the one stolen from, or offered to)
  EXPECT_EQ(describe(state, move(Action::Kind::MoveBlockade, 0, 1), stars(1)),
            "Juno moves the blockade and steals from you.");
  EXPECT_TRUE(
      describe(state, move(Action::Kind::OfferTrade, 1, 2, 1), stars(1)).ends_with(" to you."));
}

TEST(DescribeTest, AStealSaysWhoFromWhomAndTheCardOnlyToThem) {
  State state = TestGames::cornersAtMain();
  state.victims = {1};
  const Action steal = move(Action::Kind::Steal, static_cast<int>(Resource::Water));
  // (no one playing: all of it; the thief or the victim: the card too)
  EXPECT_EQ(describe(state, steal, stars()), "Juno steals 1 water from Vega.");
  EXPECT_EQ(describe(state, steal, stars(0)), "You steal 1 water from Vega.");
  EXPECT_EQ(describe(state, steal, stars(1)), "Juno steals 1 water from you.");
  // (anyone else sees a card go, not which)
  EXPECT_EQ(describe(state, steal, stars(2)), "Juno steals a card from Vega.");
  // (people sharing a console, each by name: the words are seen by all of
  // them, so not which)
  Cast shared = stars();
  shared.onlookers = false;
  EXPECT_EQ(describe(state, steal, shared), "Juno steals a card from Vega.");
}

TEST(DescribeTest, ABankTradeSaysHowManyAreGiven) {
  const State state = TestGames::cornersAtMain();
  const int rate = tradeRateOf(state, 0);
  EXPECT_EQ(describe(state,
                     move(Action::Kind::Trade, static_cast<int>(Resource::Water),
                          static_cast<int>(Resource::Fuel)),
                     stars()),
            "Juno trades " + std::to_string(rate) + " water for 1 fuel.");
}

TEST(DescribeTest, AHomeDieIsTheTurnsPlayers) {
  const State state = TestGames::cornersAtMain();
  const Action food = move(Action::Kind::RollHomeDie, static_cast<int>(Resource::Food));
  EXPECT_EQ(describe(state, food, stars()), "Juno's home die gives food.");
  EXPECT_EQ(describe(state, food, stars(0)), "Your home die gives food.");
  EXPECT_EQ(describe(state, move(Action::Kind::RollHomeDie, kResources), stars()),
            "Juno's home die: their choice.");
}
