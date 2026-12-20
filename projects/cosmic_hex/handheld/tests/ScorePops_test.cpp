// Points and badges pop as they're won: not at the first look, each new
// one growing past its size and settling, several one after another
#include <CosmicHex/Handheld/ScorePops.hpp>

#include <gtest/gtest.h>

#include <optional>
#include <vector>

using namespace CosmicHex::Handheld;

TEST(ScorePopsTest, NewPointsPopInTurn) {
  ScorePops pops;
  pops.saw({3, 1}, {0, 0}, 0);
  EXPECT_FLOAT_EQ(pops.dash(0, 2, 0.1), 1); // (there already)
  EXPECT_FALSE(pops.popping(0.1));
  pops.saw({5, 1}, {1, 0}, 10);
  EXPECT_FLOAT_EQ(pops.dash(0, 3, 10), 0);                       // (just won: not in yet)
  EXPECT_GT(pops.dash(0, 3, 10 + ScorePops::kSeconds * 0.7), 1); // (past its size)
  EXPECT_FLOAT_EQ(pops.dash(0, 4, 10.05), 0);                    // (the second after the first)
  EXPECT_FLOAT_EQ(pops.dash(0, 3, 12), 1);
  EXPECT_FLOAT_EQ(pops.dash(1, 0, 10.2), 1); // (another player's: unchanged)
  EXPECT_LT(pops.badge(0, 0, 10.1), 1);
  EXPECT_TRUE(pops.popping(10.2));
  EXPECT_FALSE(pops.popping(12));
  // (fewer, as at a new game: nothing pops)
  pops.saw({0, 0}, {0, 0}, 20);
  EXPECT_FALSE(pops.popping(20.1));
}

// Each point and badge popping in has its sound, marked on the same clock as
// it's most of its size: a point's note a step higher for each of the
// total, a badge's pair; another player's softer, yours full. The marks
// are those since nothing popped, under one key until all have settled
TEST(ScorePopsTest, EachPopHasItsSound) {
  ScorePops pops;
  pops.saw({3, 1}, {0, 0}, 0);
  EXPECT_EQ(pops.soundKey(0.1), std::nullopt);
  pops.saw({5, 1}, {1, 0}, 10);
  const auto key = pops.soundKey(10);
  ASSERT_TRUE(key.has_value());
  std::vector<SoundMark> marks = pops.soundMarks(0);
  std::vector<SoundMark> points, badges;
  for (const SoundMark &mark : marks)
    (mark.moment == SoundMoment::Point ? points : badges).push_back(mark);
  ASSERT_EQ(points.size(), 2u); // (the 4th and 5th points)
  EXPECT_NEAR(points[0].at, 10 + ScorePops::kSoundAt, 1e-6);
  EXPECT_NEAR(points[1].at, 10 + ScorePops::kSoundAt + ScorePops::kStagger, 1e-6);
  EXPECT_FLOAT_EQ(points[0].pitch, pitchOfSteps(pointSteps(4)));
  EXPECT_GT(points[1].pitch, points[0].pitch);
  EXPECT_FLOAT_EQ(points[0].loudness, 1);
  ASSERT_EQ(badges.size(), kBadgeSteps.size());
  EXPECT_GT(badges[1].pitch, badges[0].pitch);
  EXPECT_NEAR(badges[1].at - badges[0].at, kBadgeBeat, 1e-9);
  for (const SoundMark &mark : marks) { // (each while it pops)
    EXPECT_TRUE(pops.popping(mark.at));
    EXPECT_GT(pops.dash(0, 3, mark.at), 0.5f);
  }
  // Another player's, while yours pop: the same key, softer
  pops.saw({5, 2}, {1, 0}, 10.2);
  EXPECT_EQ(pops.soundKey(10.2), key);
  marks = pops.soundMarks(0);
  ASSERT_EQ(marks.size(), 5u);
  EXPECT_FLOAT_EQ(marks[2].loudness, kQuieterBots);
  EXPECT_FLOAT_EQ(marks[2].pitch, pitchOfSteps(pointSteps(2)));
  // (watching, everyone's full)
  for (const SoundMark &mark : pops.soundMarks(-1))
    EXPECT_FLOAT_EQ(mark.loudness, 1);
  // Once all have settled, none; the next under a new key, its own marks alone
  EXPECT_EQ(pops.soundKey(12), std::nullopt);
  pops.saw({6, 2}, {1, 0}, 20);
  ASSERT_NE(pops.soundKey(20), key);
  ASSERT_EQ(pops.soundMarks(0).size(), 1u);
  EXPECT_FLOAT_EQ(pops.soundMarks(0)[0].pitch, pitchOfSteps(pointSteps(6)));
}
