// A ship's move made a moment (ShipCloseUp): watched close, the camera's
// way in, a flight with a rocket's weight and a beat on the landed ship,
// within the time a host waits for every screen; on Quick bots no way in;
// none, the board's usual move (the flight's own weight: BoardMotion_test)
#include <CosmicHex/Handheld/ShipCloseUp.hpp>

#include <gtest/gtest.h>

using namespace CosmicHex::Handheld;

TEST(ShipCloseUpTest, NoneIsTheBoardsUsualMove) {
  const ShipCloseUp none = ShipCloseUp::none();
  EXPECT_FALSE(none.watched);
  EXPECT_DOUBLE_EQ(none.seconds(), kSecondsAnimating);
  EXPECT_FLOAT_EQ(none.flightAt(kSecondsAnimating / 2), 0.5f);
  // (the pieces, a chip dropping and a building's dust, as the board had them)
  EXPECT_DOUBLE_EQ(none.boardMoving(), kSecondsAnimating + kSecondsChipDrop);
}

// The camera's way in is as long as it needs, within a moment and the
// slowest zoom from the whole board; the ship waits for it, then flies a
// little under a second and lands
TEST(ShipCloseUpTest, TheShipWaitsForTheCameraThenFlies) {
  EXPECT_DOUBLE_EQ(ShipCloseUp::closeUp(0.6).lead, 0.6);
  EXPECT_DOUBLE_EQ(ShipCloseUp::closeUp(0).lead, ShipCloseUp::kLeastLead);
  EXPECT_DOUBLE_EQ(ShipCloseUp::closeUp(3).lead, ShipCloseUp::kMostLead);
  const ShipCloseUp move = ShipCloseUp::closeUp(0.6);
  EXPECT_TRUE(move.watched);
  EXPECT_GE(move.flight, 0.9);
  EXPECT_LE(move.flight, 1.0);
  EXPECT_FLOAT_EQ(move.flightAt(move.lead / 2), 0);
  EXPECT_FLOAT_EQ(move.flightAt(move.lead + move.flight), 1);
  EXPECT_NEAR(move.sinceLanded(move.lead + move.flight + 0.1), 0.1, 1e-9);
  EXPECT_GE(move.boardMoving(), move.seconds());
}

// Bots on Quick: no way in, the ship off at once (watching adds no waiting)
TEST(ShipCloseUpTest, NoWayInWhenQuick) {
  const ShipCloseUp quick = ShipCloseUp::closeUp(0.8, false);
  EXPECT_DOUBLE_EQ(quick.lead, 0);
  EXPECT_GT(quick.flightAt(0.01), 0);
  EXPECT_LT(quick.boardMoving(), ShipCloseUp::closeUp(0.8).boardMoving() - 0.7);
}

// The longest move watched close, the camera's way in from the whole
// board, is within the 3 s a host waits for every device's screens
// (HostSettings::paceCap): between devices the host's timing is as it was
TEST(ShipCloseUpTest, WithinTheTimeAHostWaits) {
  EXPECT_LT(ShipCloseUp::closeUp(ShipCloseUp::kMostLead).boardMoving(), 2.5);
}
