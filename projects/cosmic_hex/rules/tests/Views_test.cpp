// Each player's view of a game, as network play will keep it: 2,000
// seeded games between quick random players (buying, keeping, playing and
// revealing cards often), on the rules' first version and the agreed rules,
// two to four players. The host plays the whole game; every player, and an
// onlooker, follows it on a view fed only the actions as they may see them
// (redactFor). After every action, each view's open-state checksum matches
// the host's, its own hand is the host's, and it holds none of another's
// cards; no player's stream ever carries another's card. A view also offers
// its player exactly the host's legal moves.
#include "TestGames.hpp"

#include <CosmicHex/TradingRule.hpp>
#include <CosmicHex/Views.hpp>

#include <GameBots/Bots.hpp>
#include <SeededRandom/Generator.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

namespace CosmicHex {
namespace {

using Kind = Action::Kind;

bool isCardMove(Kind kind) {
  switch (kind) {
  case Kind::BuyContract:
  case Kind::KeepContract:
  case Kind::RevealContract:
  case Kind::PlayEnforcer:
  case Kind::PlayCartel:
  case Kind::PlayShipyard:
  case Kind::PlaySupplyDrop:
    return true;
  default:
    return false;
  }
}

// A quick player: half the time a card move if there's one (so the hidden
// cards are dealt, kept, played and revealed often), otherwise any legal
// move (GameBots' RandomBot); trades by the bots' trading rule, sometimes
// countering
Action quickMove(const State &state, const std::vector<Action> &legal,
                 SeededRandom::Generator &random) {
  if (state.phase == Phase::Trading || state.phase == Phase::TradeReply ||
      state.phase == Phase::TradeCounter)
    return tradingRuleMove(state, random.below(2) == 0);
  std::vector<Action> cardMoves;
  std::ranges::copy_if(legal, std::back_inserter(cardMoves),
                       [](const Action &action) { return isCardMove(action.kind); });
  if (!cardMoves.empty() && random.below(2) == 0)
    return cardMoves[random.below(static_cast<std::uint32_t>(cardMoves.size()))];
  return GameBots::RandomBot<Game>().choose(state, random);
}

// The game for a seed: the agreed rules on each count's default board
// with trading between players, or one game in four the rules' first
// version (on hexes, where a random ship's moves are slow to work out); 2
// to 4 players, anyone first
State gameFor(std::uint64_t seed) {
  const int players = 2 + static_cast<int>(seed % 3);
  const int first = static_cast<int>(seed / 3 % static_cast<std::uint64_t>(players));
  if (seed % 4 == 0)
    return newGame(players, Settings{}, first);
  Settings settings = agreedRules(boardChoices(players).front().board, players);
  settings.playerTrading = true;
  return newGame(players, settings, first);
}

// Every card here unknown, or none dealt
bool allUnknown(const std::vector<int> &cards) {
  return std::ranges::all_of(cards, [](int id) { return id == kUnknownCard; });
}

struct Tally {
  int games = 0, actions = 0, dealtToOthers = 0, revealed = 0, played = 0, legalChecked = 0;
};

constexpr int kOnlooker = -1;

// Plays the seed's game to its end (or kMostActions), checking every view
// after every action; false at the first failure
// (and, if asked, compares the whole open state, and each player's legal
// moves in the view and the host's game, after every action: slower)
bool playAndFollow(std::uint64_t seed, Tally &tally, bool closely) {
  constexpr int kMostActions = 2500;
  State host = gameFor(seed);
  SeededRandom::Generator dealer(seed, 1), players(seed, 2);
  std::vector<int> seats{kOnlooker};
  for (int p = 0; p < host.players; ++p)
    seats.push_back(p);
  std::vector<State> views;
  views.reserve(seats.size());
  for (int seat : seats)
    views.push_back(viewFor(host, seat));
  ++tally.games;
  for (int played = 0; played < kMostActions && !Game::isOver(host); ++played) {
    const int mover = Game::currentPlayer(host);
    Action action;
    if (mover == GameBots::kDealer) {
      action = Game::dealerAction(host, dealer);
    } else {
      const std::vector<Action> legal = Game::legalActions(host);
      // The view offers its player exactly the host's moves
      const auto seat = static_cast<std::size_t>(mover) + 1; // (views[0]: the onlooker's)
      if (closely && Game::legalActions(views[seat]) != legal)
        ADD_FAILURE() << "seed " << seed << ", action " << played << ": other moves in the view";
      tally.legalChecked += closely;
      action = quickMove(host, legal, players);
    }
    std::vector<Action> seen;
    seen.reserve(seats.size());
    for (int seat : seats)
      seen.push_back(redactFor(host, action, seat));
    if (action.kind == Kind::DealContracts && host.players > 1)
      ++tally.dealtToOthers;
    tally.revealed += action.kind == Kind::RevealContract;
    tally.played += isCardMove(action.kind) && action.kind != Kind::BuyContract &&
                    action.kind != Kind::KeepContract && action.kind != Kind::RevealContract;
    const int turn = host.turn;
    if (!Game::apply(host, action)) {
      ADD_FAILURE() << "seed " << seed << ": the host refused " << Game::writeAction(action);
      return false;
    }
    ++tally.actions;
    const std::uint32_t checksum = publicChecksum(host);
    for (std::size_t i = 0; i < seats.size(); ++i) {
      const int seat = seats[i];
      const auto where = [&] {
        return "seed " + std::to_string(seed) + ", action " + std::to_string(played) + " (" +
               Game::writeAction(action) + "), seat " + std::to_string(seat);
      };
      // No one's stream carries another's card
      if (turn != seat && seen[i].kind == Kind::DealContracts) {
        EXPECT_TRUE(seen[i].a == kUnknownCard && (seen[i].b == kUnknownCard || seen[i].b < 0))
            << where() << ": " << Game::writeAction(seen[i]);
      }
      if (turn != seat && seen[i].kind == Kind::KeepContract) {
        EXPECT_EQ(seen[i].a, kUnknownCard) << where();
      }
      State &view = views[i];
      if (!Game::apply(view, seen[i])) {
        ADD_FAILURE() << where() << ": the view refused " << Game::writeAction(seen[i]);
        return false;
      }
      if (publicChecksum(view) != checksum) {
        ADD_FAILURE() << where() << ": out of step\nhost:\n"
                      << Game::writeState(viewFor(host, kOnlooker)) << "view:\n"
                      << Game::writeState(viewFor(view, kOnlooker));
        return false;
      }
      // Its own cards as they are; none of another's
      for (int p = 0; p < host.players; ++p) {
        const auto &held = view.player[static_cast<std::size_t>(p)].contracts;
        if (p == seat) {
          EXPECT_EQ(held, host.player[static_cast<std::size_t>(p)].contracts) << where();
        } else {
          EXPECT_TRUE(allUnknown(held)) << where();
        }
      }
      if (view.turn != seat) {
        EXPECT_TRUE(std::ranges::all_of(view.offered, [](int id) {
          return id == kUnknownCard || id < 0;
        })) << where();
      }
      // The whole open state the same (fields the checksum might miss)
      if (closely && viewFor(view, kOnlooker) != viewFor(host, kOnlooker)) {
        ADD_FAILURE() << where() << ": the open state differs, the checksum the same";
        return false;
      }
    }
  }
  for (const State &view : views)
    EXPECT_EQ(viewFor(view, kOnlooker), viewFor(host, kOnlooker))
        << "seed " << seed << " at its end";
  return true;
}

// The games in four parts (a shard each, run side by side), each part's
// first games followed closely
class EverySeatsView : public testing::TestWithParam<int> {};

TEST_P(EverySeatsView, FollowsTheHostsGame) {
  constexpr std::uint64_t kGamesAPart = 500;
  constexpr std::uint64_t kClosely = 40;
  const std::uint64_t from = 1 + kGamesAPart * static_cast<std::uint64_t>(GetParam());
  Tally tally;
  for (std::uint64_t seed = from; seed < from + kGamesAPart; ++seed)
    if (!playAndFollow(seed, tally, seed < from + kClosely))
      break;
  EXPECT_EQ(tally.games, static_cast<int>(kGamesAPart));
  // The hidden cards went round: dealt, revealed and played many times
  EXPECT_GT(tally.dealtToOthers, 2000);
  EXPECT_GT(tally.revealed, 30);
  EXPECT_GT(tally.played, 2000);
  std::cout << tally.games << " games, " << tally.actions << " actions, " << tally.dealtToOthers
            << " deals, " << tally.revealed << " Charters revealed, " << tally.played
            << " cards played; " << tally.legalChecked << " players' moves compared\n";
}

INSTANTIATE_TEST_SUITE_P(ViewsTest, EverySeatsView, testing::Range(0, 4));

// A view hides others' cards, those being dealt to them and the deck, and
// nothing else; an onlooker's hides every hand
TEST(ViewsTest, AViewHidesOnlyOthersCards) {
  State state = newGame(3);
  state.player[0].contracts = {kEnforcerCard, 21};
  state.player[1].contracts = {kCartelCard};
  state.player[1].boughtThisTurn = {kCartelCard};
  state.turn = 1;
  state.phase = Phase::KeepContract;
  state.offered = {kSupplyDropCard, -1};
  const State view = viewFor(state, 0);
  EXPECT_EQ(view.player[0].contracts, (std::vector<int>{kEnforcerCard, 21}));
  EXPECT_EQ(view.player[1].contracts, std::vector<int>{kUnknownCard});
  EXPECT_TRUE(view.player[1].boughtThisTurn.empty());
  EXPECT_EQ(view.offered, (std::array<int, 2>{kUnknownCard, -1}));
  EXPECT_EQ(view.deck.size(), state.deck.size());
  EXPECT_TRUE(allUnknown(view.deck));
  EXPECT_EQ(view.player[0].resources, state.player[0].resources); // (open)
  EXPECT_EQ(viewFor(state, 1).offered, state.offered);            // (theirs to see)
  EXPECT_EQ(viewFor(state, kOnlooker).player[0].contracts,
            (std::vector<int>{kUnknownCard, kUnknownCard}));
}

// The cards dealt to another player, and the one they keep, are unknown to
// the rest; every other action is the same for all
TEST(ViewsTest, OnlyAnothersDealtAndKeptCardsAreRedacted) {
  State state = newGame(3);
  state.turn = 1;
  const Action deal{Kind::DealContracts, 21, kEnforcerCard};
  EXPECT_EQ(redactFor(state, deal, 1), deal);
  EXPECT_EQ(redactFor(state, deal, 0), (Action{Kind::DealContracts, kUnknownCard, kUnknownCard}));
  EXPECT_EQ(redactFor(state, {Kind::DealContracts, 21, -1}, 2),
            (Action{Kind::DealContracts, kUnknownCard, -1})); // (the last card)
  EXPECT_EQ(redactFor(state, {Kind::KeepContract, 21}, kOnlooker),
            (Action{Kind::KeepContract, kUnknownCard}));
  for (const Action open : {Action{Kind::RevealContract, 21}, Action{Kind::PlayEnforcer},
                            Action{Kind::Steal, 2}, Action{Kind::Roll, 3, 4}})
    EXPECT_EQ(redactFor(state, open, 0), open);
  // (by whose turn it was alone, as the console's moves keep them: the same)
  EXPECT_EQ(redactFor(1, deal, 0), redactFor(state, deal, 0));
  EXPECT_EQ(redactFor(1, deal, 1), deal);
}

// The checksum covers what's open and nothing hidden
TEST(ViewsTest, TheChecksumIsOfTheOpenStateOnly) {
  const State state = newGame(4);
  State otherCards = state;
  otherCards.player[2].contracts = {21};
  State sameCount = otherCards;
  sameCount.player[2].contracts = {kEnforcerCard};
  std::ranges::reverse(sameCount.deck);
  EXPECT_NE(publicChecksum(otherCards), publicChecksum(state)); // (a card more)
  EXPECT_EQ(publicChecksum(sameCount), publicChecksum(otherCards));
  State moreResources = state;
  ++moreResources.player[1].resources[0];
  EXPECT_NE(publicChecksum(moreResources), publicChecksum(state));
  EXPECT_EQ(publicChecksum(viewFor(state, 2)), publicChecksum(state));
}

} // namespace
} // namespace CosmicHex
