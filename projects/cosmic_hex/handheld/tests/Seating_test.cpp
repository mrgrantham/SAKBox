// Who sits where: people in the first seats, bots after, and the seating
// reordered; the start's two rolls: who goes first (one console), and
// everyone in order, highest first, ties rolled again (between devices)
#include <CosmicHex/Handheld/Seating.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

using namespace CosmicHex::Handheld;

TEST(SeatingTest, PeopleFirstThenBots) {
  const Seating seating = Seating::of(4, {"James", "Lee"});
  EXPECT_EQ(seating.players, 4);
  EXPECT_EQ(seating.people(), 2);
  EXPECT_TRUE(seating.isPerson(0));
  EXPECT_TRUE(seating.isPerson(1));
  EXPECT_FALSE(seating.isPerson(2));
  EXPECT_FALSE(seating.isPerson(4)); // (no such seat)
  EXPECT_EQ(seating.names[1], "Lee");
  EXPECT_EQ(seating.names[2], "");
  EXPECT_EQ(seating.firstPerson(), 0);
  EXPECT_EQ(Seating::of(3, {}).firstPerson(), -1);
  EXPECT_EQ(Seating::of(3, {"a", "b", "c", "d"}).people(), 3); // (no more than the seats)
}

TEST(SeatingTest, SeatedInAnOrder) {
  const Seating seated = Seating::of(4, {"James", "Lee"}).inOrder({2, 1, 3, 0});
  EXPECT_FALSE(seated.isPerson(0));
  EXPECT_EQ(seated.names[1], "Lee");
  EXPECT_EQ(seated.names[3], "James");
  EXPECT_EQ(seated.firstPerson(), 1);
}

namespace {
// Of two players, whether `a` rolled higher than `b` the last round both
// rolled in
bool rolledHigher(const OrderRoll &roll, int a, int b) {
  for (auto round = roll.rounds.rbegin(); round != roll.rounds.rend(); ++round) {
    const int ra = (*round)[static_cast<std::size_t>(a)],
              rb = (*round)[static_cast<std::size_t>(b)];
    if (ra > 0 && rb > 0)
      return ra > rb;
  }
  return false;
}
} // namespace

// Everyone in order: each once, everyone in the first round, each ahead of
// the next by the last round they both rolled in (a tie rolled off)
TEST(SeatingTest, TheRollOrdersEveryoneHighestFirst) {
  int rolledAgain = 0;
  for (std::uint64_t seed = 1; seed <= 300; ++seed) {
    SeededRandom::Generator random(seed);
    const int players = 3 + static_cast<int>(seed % 2);
    const OrderRoll roll = rollForOrder(random, players);
    ASSERT_EQ(static_cast<int>(roll.order.size()), players);
    std::vector<int> sorted = roll.order;
    std::ranges::sort(sorted);
    for (int p = 0; p < players; ++p)
      EXPECT_EQ(sorted[static_cast<std::size_t>(p)], p);
    for (const int rolled : roll.rounds.front())
      EXPECT_TRUE(rolled >= 1 && rolled <= 6);
    for (std::size_t i = 0; i + 1 < roll.order.size(); ++i)
      EXPECT_TRUE(rolledHigher(roll, roll.order[i], roll.order[i + 1])) << "seed " << seed;
    rolledAgain += roll.rounds.size() > 1 ? 1 : 0;
  }
  EXPECT_GT(rolledAgain, 100); // (ties are common: four dice of six)
}

// Who goes first is the same player the whole order puts first: the same
// dice, the highest tie rolled off first
TEST(SeatingTest, WhoGoesFirstIsTheOrdersFirst) {
  for (std::uint64_t seed = 1; seed <= 300; ++seed) {
    SeededRandom::Generator forFirst(seed), forOrder(seed);
    const FirstRoll first = rollForFirst(forFirst, 4);
    const OrderRoll order = rollForOrder(forOrder, 4);
    EXPECT_EQ(first.first, order.order.front()) << "seed " << seed;
    EXPECT_EQ(first.rounds.front(), order.rounds.front());
  }
}
