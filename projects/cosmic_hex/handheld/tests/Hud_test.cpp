// An explorer badge as the mockup has it: a star inside a hexagon's
// outline, both yellow (it was a plain filled hexagon), the star clear of
// the outline at the HUD's size on a DS and a 3DS and the panels' size
#include <CosmicHex/Handheld/Hud.hpp>

#include <ScratchPadd/Scene/Overlay.hpp>

#include <gtest/gtest.h>

#include <cmath>
#include <string>

using namespace CosmicHex::Handheld;
namespace Scene = ScratchPadd::Scene;

namespace {
constexpr float kX = 40, kY = 30;
float fromMiddle(float x, float y) { return std::hypot(x - kX, y - kY); }
} // namespace

TEST(HudTest, ABadgesStarIsInsideItsHexagon) {
  for (const float radius : {kBadgeRadius, 5.5f, kBadgeRadius * 400 / 256}) {
    // (the hexagon's inner circle, less its 1-point outline)
    const float inside = radius * std::cos(3.14159265f / 6) - 1;
    float furthest = 0;
    for (const BadgeCorner &corner : badgeStar(kX, kY, radius))
      furthest = std::max(furthest, fromMiddle(corner.x, corner.y));
    EXPECT_LT(furthest, inside) << "radius " << radius;
    // (and big enough to see: its points over half the hexagon's size)
    EXPECT_GT(furthest, 0.5f * radius) << "radius " << radius;
  }
}

TEST(HudTest, AnEarnedBadgeIsAStarInAHexagonBothYellow) {
  Scene::Overlay overlay;
  drawBadge(overlay, kX, kY, kBadgeRadius, true);
  int nearTheMiddle = 0;
  for (const Scene::Overlay::Vertex &v : overlay.triangles()) {
    EXPECT_EQ(v.colour, Palette::kHighlight);
    EXPECT_LE(fromMiddle(v.x, v.y), kBadgeRadius + 1); // (nothing outside the hexagon)
    if (fromMiddle(v.x, v.y) < 1)
      ++nearTheMiddle; // (the star's triangles meet in the middle)
  }
  EXPECT_GE(nearTheMiddle, 10);
}

TEST(HudTest, AnEmptySlotIsADimOutline) {
  Scene::Overlay overlay;
  drawBadge(overlay, kX, kY, kBadgeRadius, false);
  ASSERT_FALSE(overlay.triangles().empty());
  for (const Scene::Overlay::Vertex &v : overlay.triangles()) {
    EXPECT_EQ(v.colour, kEmptyBadge);
    EXPECT_GT(fromMiddle(v.x, v.y), kBadgeRadius - 2); // (an outline: nothing in the middle)
  }
}

// The HUD's top rows on a desktop's board: their console size up to
// kConsoleSizeUpTo across, and as many times bigger as the board is wider
// (twice at 1440 x 900, UI size 1; 1.7 times at 2560 x 1440, UI size 2), but
// never taller a share of the board than on a 3DS; a console's always 1. How
// far down they reach grows with them
TEST(HudTest, TheTopRowsGrowWithADesktopsBoard) {
  EXPECT_FLOAT_EQ(desktopGrowth(StageLayout::Desktop, 1104, 900), 2);
  EXPECT_NEAR(desktopGrowth(StageLayout::Desktop, 952, 720), 1.72f, 0.01f);
  EXPECT_FLOAT_EQ(desktopGrowth(StageLayout::Desktop, 552, 900), 1);
  EXPECT_FLOAT_EQ(desktopGrowth(StageLayout::Desktop, 392, 450), 1);
  EXPECT_FLOAT_EQ(desktopGrowth(StageLayout::Desktop, 1400, 360), 1.5f); // (by its height)
  EXPECT_FLOAT_EQ(desktopGrowth(StageLayout::Console, 256, 192), 1);
  EXPECT_FLOAT_EQ(desktopGrowth(StageLayout::Console, 400, 240), 1);
  EXPECT_FLOAT_EQ(desktopGrowth(StageLayout::TwoScreens, 400, 240), 1);
  const float onA3ds = topRowsBottom(StageLayout::Console, 400, 240);
  EXPECT_FLOAT_EQ(topRowsBottom(StageLayout::Desktop, 1104, 900), 2 * onA3ds);
  EXPECT_FLOAT_EQ(topRowsBottom(StageLayout::Desktop, 552, 900), onA3ds);
}

// The last move cut to the screen's width, on a band of its own above the
// screen's foot (the HUD's drawing: TopViews_test)
TEST(HudTest, ALongLastMoveIsCutToTheScreen) {
  const std::string longest =
      "Altair plays an Interstellar Cartel: everyone's crystals, and more words besides.";
  const std::string fitted = fittedLine(longest, 248);
  EXPECT_LE(Scene::Overlay::textWidth(fitted), 248);
  EXPECT_TRUE(fitted.ends_with("..."));
  EXPECT_EQ(fittedLine("Lyra builds a ship.", 248), "Lyra builds a ship.");
  // (the band above the screen's foot, a line tall and a little more)
  EXPECT_LT(lastMoveBandTop(192), 192 - Scene::Overlay::lineHeight());
  EXPECT_GT(lastMoveBandTop(192), 192 - 2 * Scene::Overlay::lineHeight());
}
