// A ship's move made a moment (ShipCloseUp): your own about a second and
// three quarters, the camera easing in before the ship flies, there while it flies
// and lands, and easing back; another's under half a second, the camera
// leaning in and out as it flies; none, the board's usual move
#include <CosmicHex/Handheld/BoardView.hpp>
#include <CosmicHex/Handheld/ShipCloseUp.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

using namespace CosmicHex::Handheld;
using ScratchPadd::Scene::Vector3;

TEST(ShipCloseUpTest, NoneIsTheBoardsUsualMove) {
  const ShipCloseUp none = ShipCloseUp::none();
  EXPECT_DOUBLE_EQ(none.seconds(), kSecondsAnimating);
  EXPECT_FLOAT_EQ(none.flightAt(kSecondsAnimating / 2), 0.5f);
  EXPECT_FLOAT_EQ(none.nearness(0.2), 0);
  // (the pieces, a chip dropping and a building's dust, as the board had them)
  EXPECT_DOUBLE_EQ(none.boardMoving(), kSecondsAnimating + kSecondsChipDrop);
}

TEST(ShipCloseUpTest, YourMoveEasesInFliesHoldsAndEasesBack) {
  const ShipCloseUp yours = ShipCloseUp::yours();
  EXPECT_NEAR(yours.seconds(), 1.75, 0.05);
  // The ship waits for the camera, then flies and lands
  EXPECT_FLOAT_EQ(yours.flightAt(yours.lead / 2), 0);
  EXPECT_FLOAT_EQ(yours.flightAt(yours.lead + yours.flight), 1);
  // Slow in: hardly moved at first, there by the time it flies
  EXPECT_LT(yours.nearness(yours.lead * 0.1), 0.05f);
  float last = 0;
  for (double t = 0; t <= yours.lead; t += yours.lead / 10) {
    EXPECT_GE(yours.nearness(t), last);
    last = yours.nearness(t);
  }
  EXPECT_FLOAT_EQ(yours.nearness(yours.lead + yours.flight / 2), 1);
  EXPECT_FLOAT_EQ(yours.nearness(yours.lead + yours.flight + yours.hold / 2), 1); // (the beat)
  // ...and slow out, back where it was at the end
  const double out = yours.lead + yours.flight + yours.hold;
  EXPECT_GT(yours.nearness(out + yours.back * 0.1), 0.95f);
  EXPECT_FLOAT_EQ(yours.nearness(yours.seconds()), 0);
  EXPECT_GE(yours.boardMoving(), yours.seconds());
}

// Your close-up comes in and goes back without a lunge: the camera's
// nearness changes at most 0.08 a frame at 60 frames a second, in and out
// (at 0.3 s each way it changed 0.1, half the way and twice as close in a
// few frames)
TEST(ShipCloseUpTest, YourCloseUpComesInWithoutALunge) {
  const ShipCloseUp yours = ShipCloseUp::yours();
  constexpr double kFrame = 1.0 / 60;
  float most = 0;
  for (double t = 0; t < yours.seconds(); t += kFrame)
    most = std::max(most, std::abs(yours.nearness(t + kFrame) - yours.nearness(t)));
  EXPECT_LT(most, 0.08f);
  EXPECT_GT(most, 0.05f); // (still a move, not a drift)
}

TEST(ShipCloseUpTest, AnothersMoveIsQuickAndOnlyLeans) {
  const ShipCloseUp others = ShipCloseUp::others();
  EXPECT_LT(others.seconds(), 0.5);
  EXPECT_FLOAT_EQ(others.flightAt(0), 0);
  EXPECT_GT(others.flightAt(0.01), 0); // (flying at once)
  EXPECT_FLOAT_EQ(others.nearness(0), 0);
  EXPECT_FLOAT_EQ(others.nearness(others.flight / 2), others.nearest);
  EXPECT_FLOAT_EQ(others.nearness(others.flight), 0);
  EXPECT_LT(others.nearest, 0.5f);
}

// Near the ship, the camera looks at it from half as far, the same way;
// not near, it's the game's own
TEST(ShipCloseUpTest, TheCameraComesToTheShip) {
  const ShipCloseUp yours = ShipCloseUp::yours();
  const auto game = gameCamera(0.3f);
  const Vector3 ship{2, 0.4f, -1};
  const auto close = yours.camera(game, ship, yours.lead + yours.flight / 2);
  EXPECT_NEAR(close.target.x, 2, 1e-4f);
  EXPECT_NEAR(close.target.y, 0, 1e-4f); // (on the board under it)
  EXPECT_NEAR(close.target.z, -1, 1e-4f);
  const Vector3 back = game.eye - game.target, nearBack = close.eye - close.target;
  EXPECT_NEAR(nearBack.length(), back.length() * (1 - ShipCloseUp::kCloser), 1e-3f);
  EXPECT_NEAR(nearBack.normalised().dot(back.normalised()), 1, 1e-4f);
  const auto still = yours.camera(game, ship, yours.seconds() + 0.1);
  EXPECT_NEAR((still.eye - game.eye).length(), 0, 1e-5f);
}

// Over a desktop player's own look at the board (ViewControl: zoomed and
// orbited), the close-up looks the way they look and comes back to it
TEST(ShipCloseUpTest, BackToThePlayersOwnView) {
  const auto game = gameCamera(0);
  ViewControl view;
  view.zoom(game, 3);
  view.orbit(game, 12, 8);
  const auto theirs = view.apply(game);
  const ShipCloseUp yours = ShipCloseUp::yours();
  const Vector3 ship{1, 0, 1};
  const auto during = yours.camera(theirs, ship, yours.lead + yours.flight / 2);
  EXPECT_GT((during.eye - theirs.eye).length(), 0.5f);
  EXPECT_NEAR(
      (during.eye - during.target).normalised().dot((theirs.eye - theirs.target).normalised()), 1,
      1e-4f);
  const auto after = yours.camera(theirs, ship, yours.seconds());
  EXPECT_NEAR((after.eye - theirs.eye).length(), 0, 1e-5f);
  EXPECT_NEAR((after.target - theirs.target).length(), 0, 1e-5f);
}
