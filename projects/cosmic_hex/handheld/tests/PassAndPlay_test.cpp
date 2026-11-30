// One console passed round the people at a table: who holds it, when it's
// passed (another person's move, never a bot's), and what the screens get
// meanwhile: the holder's view of the game, no one's while it's passed,
// everything once it's over or when only bots play. A whole game of two
// people and two bots, every state the screens would get checked
// (secretsIn)
#include <CosmicHex/Handheld/PassAndPlay.hpp>
#include <CosmicHex/Handheld/TableSnapshot.hpp>

#include <gtest/gtest.h>

#include <SeededRandom/Generator.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

using namespace CosmicHex;
using namespace CosmicHex::Handheld;

namespace {
TableSettings tableOf(const Seating &seating, std::uint64_t seed) {
  TableSettings settings{.seats = seating.seats, .botIterations = 6, .seed = seed};
  settings.players = seating.players;
  settings.board = boardChoices(seating.players).front().board; // (the setup's default)
  settings.winPoints = 8;                                       // (a short game)
  settings.exhaustHomesAt = 4;
  return settings;
}

// What a whole game showed: how often the console was passed, and the
// states the screens got that showed another's cards
struct Played {
  int passes = 0, peopleMoves = 0, botMoves = 0, revealed = 0;
  bool over = false;
};

// A person's move, at random from those the screen offers them (not the
// offers to other players: a bot's answer can bring another, round again)
Action chosen(const std::vector<Action> &moves, SeededRandom::Generator &random) {
  std::vector<Action> choices;
  for (const Action &move : moves)
    if (move.kind != Action::Kind::OfferTrade)
      choices.push_back(move);
  return choices[random.below(static_cast<std::uint32_t>(choices.size()))];
}

// A game played as the app plays it, to its end or `limit` moves: each
// person's move made once they hold the console, taken as it's passed;
// each snapshot checked as it's made
Played play(const Seating &seating, std::uint64_t seed, int limit = 6000) {
  TableGame game(tableOf(seating, seed));
  SeededRandom::Generator people(seed);
  PassAndPlay seats(game.settings().seats, game.settings().players);
  Played played;
  std::size_t from = 0;
  for (int i = 0; i < limit && !game.over(); ++i) {
    const TableSnapshot snapshot = snapshotOf(game, from, false, seed, seats);
    from = game.played().size();
    EXPECT_EQ(secretsIn(snapshot, seating.people() > 0), std::vector<std::string>{})
        << "seed " << seed << " move " << i;
    const int person = game.personToMove();
    if (person < 0) {
      EXPECT_EQ(snapshot.passTo, -1); // (never passed for a bot)
      ++played.botMoves;
      if (!game.step())
        break;
      continue;
    }
    if (snapshot.passTo >= 0) {
      EXPECT_EQ(snapshot.passTo, person);
      EXPECT_EQ(snapshot.viewer, -1);
      EXPECT_FALSE(snapshot.yourMove);
      EXPECT_TRUE(seats.take(game));
      ++played.passes;
      continue;
    }
    EXPECT_EQ(snapshot.viewer, person);
    EXPECT_TRUE(snapshot.yourMove);
    EXPECT_EQ(seats.holder(), person);
    ++played.peopleMoves;
    if (!game.play(chosen(snapshot.moves, people)))
      break;
  }
  played.over = game.over();
  // (the end: every card turned over)
  const TableSnapshot last = snapshotOf(game, from, false, seed, seats);
  played.revealed = last.seesAll ? 1 : 0;
  return played;
}
} // namespace

TEST(PassAndPlayTest, TheFirstPersonHoldsItAtFirst) {
  const Seating seating = Seating::of(4, {"James", "Lee"});
  EXPECT_EQ(PassAndPlay(seating.seats, 4).holder(), 0);
  EXPECT_EQ(PassAndPlay(Seating::of(4, {}).seats, 4).holder(), -1);
  EXPECT_EQ(PassAndPlay().holder(), -1);
}

// Two people and two bots: the console passed between the people (never
// for a bot's move), each person's moves made from their own view, no
// state showing another's cards, the game played to its end, and every
// card shown then
TEST(PassAndPlayTest, AGameOfTwoPeopleAndTwoBots) {
  for (std::uint64_t seed = 1; seed <= 3; ++seed) {
    const Played played = play(Seating::of(4, {"James", "Lee"}), seed);
    EXPECT_TRUE(played.over) << "seed " << seed;
    EXPECT_GT(played.passes, 4) << "seed " << seed;
    EXPECT_GT(played.peopleMoves, played.passes);
    EXPECT_GT(played.botMoves, 0);
    EXPECT_EQ(played.revealed, 1);
  }
}

// Alone, it's never passed: the one person holds it throughout; and the
// bots' cards are hidden from them all the same
TEST(PassAndPlayTest, OnePersonNeverPassesIt) {
  const Played played = play(Seating::of(3, {"James"}), 5);
  EXPECT_TRUE(played.over);
  EXPECT_EQ(played.passes, 0);
}

// Four people, no bots: passed at every turn (a while of it: people
// moving at random may take long to win)
TEST(PassAndPlayTest, FourPeople) {
  const Played played = play(Seating::of(4, {"A", "B", "C", "D"}), 2, 1500);
  EXPECT_GT(played.botMoves, 0); // (the dealer's draws, still)
  EXPECT_GT(played.passes, 20);
}

// Bots watched: everything seen, no one's view; and the check knows the
// difference: everything seen with people playing is a leak
TEST(PassAndPlayTest, WatchedBotsSeeEverything) {
  TableGame game(tableOf(Seating::of(4, {}), 4));
  const PassAndPlay seats(game.settings().seats, 4);
  while (game.played().size() < 40 && game.step()) {
  }
  const TableSnapshot snapshot = snapshotOf(game, 0, false, 4, seats);
  EXPECT_TRUE(snapshot.seesAll);
  EXPECT_EQ(snapshot.viewer, -1);
  EXPECT_EQ(snapshot.state.deck, game.state().deck);
  EXPECT_EQ(secretsIn(snapshot, false), std::vector<std::string>{});
  EXPECT_NE(secretsIn(snapshot, true), std::vector<std::string>{});
}
