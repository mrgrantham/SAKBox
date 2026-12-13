// FrameMeter_test.cpp - the DS's measuring build's readout (FrameMeter.hpp)

#include <CosmicHex/Handheld/FrameMeter.hpp>

#include <gtest/gtest.h>

using CosmicHex::Handheld::FrameMeter;

// Nothing is said until a second has been measured
TEST(FrameMeter, SaysNothingBeforeASecond) {
  FrameMeter meter;
  for (int i = 0; i < 30; ++i)
    meter.drawn(i / 60.0, 4, 900);
  EXPECT_FALSE(meter.ready());
}

// A second at 60 frames: the 3D's time, the period and the polygons, each
// the second's average and worst and the worst since the start
TEST(FrameMeter, AveragesAndWorstOfASecond) {
  FrameMeter meter;
  for (int i = 0; i <= 60; ++i)
    meter.drawn(i / 60.0, i == 30 ? 9.0f : 4.0f, i == 10 ? 1500u : 1000u);
  ASSERT_TRUE(meter.ready());
  const auto lines = meter.lines();
  EXPECT_EQ(lines[0], "3D ms 4.1 9.0 | 9.0");
  EXPECT_EQ(lines[1], "frame ms 16.7 16.7 | 16.7");
  EXPECT_EQ(lines[2], "polys 1008 1500 | 1500");
  EXPECT_LE(lines[0].size(), 41u); // (a DS's line)
}

// A missed refresh shows as a 33 ms period; a still board's pause (no
// frames drawn) isn't a period at all
TEST(FrameMeter, PeriodsBetweenFramesDrawnOneAfterAnother) {
  FrameMeter meter;
  meter.drawn(0, 4, 900);
  meter.drawn(1 / 60.0, 4, 900);
  meter.drawn(3 / 60.0, 4, 900); // (one missed)
  meter.drawn(5.0, 4, 900);      // (after a still board)
  EXPECT_NEAR(meter.worstPeriod(), 33.3f, 0.1f);
}

// A second with one frame drawn (a still board, drawn again once a second)
// has no period: none said, not 0
TEST(FrameMeter, NoPeriodWhenOnlyOneFrameASecond) {
  FrameMeter meter;
  meter.drawn(0, 4, 900);
  meter.drawn(1.0, 4, 900);
  ASSERT_TRUE(meter.ready());
  EXPECT_EQ(meter.lines()[1], "frame ms - - | 0.0");
}

// The worst since the start outlasts its second, until started again
TEST(FrameMeter, WorstSinceTheStartUntilRestarted) {
  FrameMeter meter;
  meter.drawn(0, 12, 1700);
  for (int i = 1; i <= 130; ++i)
    meter.drawn(i / 60.0, 4, 1000);
  EXPECT_EQ(meter.lines()[0], "3D ms 4.0 4.0 | 12.0");
  EXPECT_EQ(meter.worstPolygons(), 1700u);
  meter.restart();
  EXPECT_FALSE(meter.ready());
  EXPECT_EQ(meter.worstDraw(), 0);
}
