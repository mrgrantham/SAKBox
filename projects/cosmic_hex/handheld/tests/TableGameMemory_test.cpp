// The table's memory over a long game, with the counting allocator linked
// (as on the consoles): what it keeps of the moves made stays small, so a
// DS's heap doesn't fill as a game goes on. Every move's words were kept
// all game (about 50 bytes a move on a DS), and the moves as made in a
// vector, which needs a block twice the size each time it doubles
#include <CosmicHex/Handheld/TableGame.hpp>
#include <ScratchPadd/MemoryStats.hpp>

#include <gtest/gtest.h>

#include <cstdio>

using namespace CosmicHex::Handheld;
namespace MS = ScratchPadd::MemoryStats;

TEST(TableGameMemoryTest, AMovesRecordStaysSmall) {
  ASSERT_TRUE(MS::linked());
  MS::Reader reader;
  TableGame game({.botIterations = 10, .frameArenaBytes = 64 * 1024, .seed = 3});
  const auto playTo = [&](std::size_t moves) {
    while (game.movesMade() < moves && !game.over())
      ASSERT_TRUE(game.step().has_value());
  };
  playTo(100);
  const std::int64_t early = reader.take().all.inUse;
  playTo(600);
  ASSERT_FALSE(game.over());
  const std::int64_t later = reader.take().all.inUse;
  const double perMove = static_cast<double>(later - early) / 500;
  std::printf("in use after 100 moves: %lld bytes; after 600: %lld (%.0f bytes a move)\n",
              static_cast<long long>(early), static_cast<long long>(later), perMove);
  // (what's left: the action log, 16 bytes a move and room to grow into,
  // and the moves as made, 20 in a deque's pieces; every move's words as
  // well were about 130)
  EXPECT_LT(perMove, 64);
  EXPECT_EQ(game.history().size(), TableGame::kMovesInWords);
}
