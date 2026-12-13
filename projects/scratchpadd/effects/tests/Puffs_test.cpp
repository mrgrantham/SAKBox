#include <ScratchPadd/Effects/Puffs.hpp>

#include <gtest/gtest.h>

#include <cmath>

using ScratchPadd::Effects::Mote;
using ScratchPadd::Effects::moteOf;
using ScratchPadd::Effects::Point;
using ScratchPadd::Effects::PuffLook;
using ScratchPadd::Effects::Puffs;

TEST(Puffs, APuffThrowsItsMotesWithinTheBudget) {
  Puffs<12> dust;
  EXPECT_EQ(dust.puff({}, {.motes = 8}), 8);
  EXPECT_EQ(dust.live(), 8u);
  // (the next gets what's left)
  EXPECT_EQ(dust.puff({}, {.motes = 8}), 4);
  EXPECT_EQ(dust.live(), 12u);
  EXPECT_EQ(dust.puff({}, {.motes = 8}), 0);
}

TEST(Puffs, MotesGoOutwardFromWhereItTouchedAndUp) {
  Puffs<16> dust;
  const Point at{2, 0, -1};
  dust.puff(at, {.motes = 8, .speed = 1, .up = 0.3f});
  dust.update(0.1f);
  float sumX = 0, sumZ = 0;
  dust.forEach([&](const Mote &mote) {
    const float dx = mote.at.x - at.x, dz = mote.at.z - at.z;
    EXPECT_GT(std::hypot(dx, dz), 0.03f); // (each has moved out)
    EXPECT_GT(mote.at.y, at.y);           // (and up)
    sumX += dx;
    sumZ += dz;
  });
  // (evenly round: they don't all go one way)
  EXPECT_LT(std::hypot(sumX, sumZ), 0.25f);
}

TEST(Puffs, AMoteSlowsSwellsAndFades) {
  const Mote start =
      moteOf({}, {.speed = 1, .life = 0.6f, .sizeFrom = 0.05f, .sizeTo = 0.2f}, 0, 0);
  Mote mote = start;
  ASSERT_TRUE(mote.update(0.1f));
  const float early = std::hypot(mote.velocity.x, mote.velocity.z);
  const float earlySize = mote.size(), earlyOpacity = mote.opacity();
  ASSERT_TRUE(mote.update(0.2f));
  EXPECT_LT(std::hypot(mote.velocity.x, mote.velocity.z), early); // (the air slows it)
  EXPECT_GT(mote.size(), earlySize);
  EXPECT_LT(mote.opacity(), earlyOpacity);
  EXPECT_LE(mote.size(), 0.2f);
}

TEST(Puffs, AllGoneByTheEndOfTheirLives) {
  Puffs<32> dust;
  dust.puff({}, {.motes = 10, .life = 0.5f});
  for (int frame = 0; frame < 30; ++frame) // (half a second at 60)
    dust.update(1.0f / 60);
  EXPECT_GT(dust.live(), 0u); // (some last a little longer than others)
  for (int frame = 0; frame < 30; ++frame)
    dust.update(1.0f / 60);
  EXPECT_EQ(dust.live(), 0u);
}

TEST(Puffs, TheSamePuffIsTheSameEveryTime) {
  const PuffLook look{.motes = 6};
  for (int i = 0; i < 6; ++i) {
    const Mote a = moteOf({1, 0, 1}, look, i, 0.37f), b = moteOf({1, 0, 1}, look, i, 0.37f);
    EXPECT_EQ(a.velocity.x, b.velocity.x);
    EXPECT_EQ(a.life, b.life);
  }
}

TEST(Puffs, MovingOnIsTheSameAtAnyFrameRate) {
  Mote a = moteOf({}, {.speed = 1}, 2, 0), b = a;
  for (int i = 0; i < 6; ++i)
    a.update(0.05f);
  for (int i = 0; i < 18; ++i)
    b.update(0.05f / 3);
  EXPECT_NEAR(a.at.x, b.at.x, 0.01f);
  EXPECT_NEAR(a.at.z, b.at.z, 0.01f);
}
