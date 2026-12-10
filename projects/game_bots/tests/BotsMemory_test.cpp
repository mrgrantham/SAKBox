// The bots' search and the heap, with ScratchPadd's counting allocator
// linked (as Cosmic Hex's console apps link it): once a bot has made its
// first move, its later searches take nothing from the heap but their few
// lists of the moves at the start (the tree and the frame arena are the
// bot's, kept from move to move), so a console's heap isn't broken into
// pieces by a search each move
#include "TestGames.hpp"

#include <GameBots/Bots.hpp>
#include <ScratchPadd/MemoryStats.hpp>

#include <gtest/gtest.h>

namespace MS = ScratchPadd::MemoryStats;
using TestGames::DiceRace;

namespace {
// A dice race's states a few turns apart, a pot to roll on or hold: moves
// to choose between
DiceRace::State turn(int n) { return DiceRace::State{.scores = {n, n}, .pot = 3}; }
} // namespace

TEST(BotsMemoryTest, ASearchAfterTheFirstLeavesTheHeapAlone) {
  ASSERT_TRUE(MS::linked());
  GameBots::Ismcts<DiceRace> bot;
  SeededRandom::Generator random(5);
  const GameBots::Budget budget{.iterations = 200, .frameArenaBytes = 64 * 1024};
  bot.choose(turn(0), random, budget); // (the first: the tree's room and the arena taken)

  MS::Reader reader;
  for (int n = 1; n <= 10; ++n)
    bot.choose(turn(n), random, budget);
  const MS::Counts heap = reader.take().all;
  // (each move's lists of the moves at the start: two small allocations)
  EXPECT_LE(heap.allocations, 10u * 2);
  EXPECT_LT(heap.bytesAllocated, 10u * 1024);
}

// A bot's first search does take from the heap (the tree's room for its
// nodes): what the test above would see each move if it weren't kept
TEST(BotsMemoryTest, TheFirstSearchTakesTheTreesRoom) {
  ASSERT_TRUE(MS::linked());
  GameBots::Ismcts<DiceRace> bot;
  SeededRandom::Generator random(5);
  MS::Reader reader;
  bot.choose(turn(0), random, {.iterations = 200, .frameArenaBytes = 64 * 1024});
  EXPECT_GE(reader.take().all.bytesAllocated, 200u * 32);
}
