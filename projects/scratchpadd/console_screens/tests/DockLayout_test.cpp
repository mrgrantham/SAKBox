// A console app's own layout on a desktop (DockLayout): the board beside
// the dock, the panels down its right edge at the UI size, several stacked
// as the plan lists them, and folding below the plan's size into a tab
// that opens them over the board's edge
#include <ScratchPadd/ConsoleScreens/DockLayout.hpp>

#include <gtest/gtest.h>

using namespace ScratchPadd::ConsoleScreens;

TEST(DockLayoutTest, TheBoardBesideTheDock) {
  const DockLayout layout = dockIn({1440, 900}, DockPlan{});
  EXPECT_FALSE(layout.folded);
  // (the dock: 320 points and a margin either side)
  EXPECT_EQ(layout.board, (Rect{0, 0, 1440 - 336, 900}));
  ASSERT_EQ(layout.panels.size(), 1u);
  EXPECT_EQ(layout.panels[0], (Rect{1440 - 8 - 320, 8, 320, 240}));
  EXPECT_TRUE(layout.tab.empty());
}

// At UI size 2 each panel pixel is two points, the dock twice as wide
TEST(DockLayoutTest, TheUiSizeScalesThePanels) {
  const DockLayout layout = dockIn({1920, 1200}, DockPlan{.uiSize = 2});
  EXPECT_EQ(layout.panels[0], (Rect{1920 - 8 - 640, 8, 640, 480}));
  EXPECT_EQ(layout.board.width, 1920 - 656);
}

// The panels top to bottom as the plan lists them, the dock as wide as the
// widest, each right-aligned
TEST(DockLayoutTest, SeveralPanelsStackDownTheDock) {
  const DockPlan plan{.panels = {{320, 240}, {200, 100}, {320, 60}}};
  const DockLayout layout = dockIn({1440, 900}, plan);
  ASSERT_EQ(layout.panels.size(), 3u);
  EXPECT_EQ(layout.panels[0], (Rect{1112, 8, 320, 240}));
  EXPECT_EQ(layout.panels[1], (Rect{1232, 256, 200, 100}));
  EXPECT_EQ(layout.panels[2], (Rect{1112, 364, 320, 60}));
  EXPECT_EQ(layout.board.width, 1440 - 336);
}

// Below the plan's size: the board the whole window, the panels put away
// behind a tab at the top right
TEST(DockLayoutTest, ASmallWindowFoldsTheDock) {
  for (const Size window : {Size{1000, 800}, Size{1300, 650}}) {
    const DockLayout layout = dockIn(window, DockPlan{});
    EXPECT_TRUE(layout.folded);
    EXPECT_EQ(layout.board, (Rect{0, 0, window.width, window.height}));
    EXPECT_TRUE(layout.panels[0].empty());
    EXPECT_EQ(layout.tab, (Rect{window.width - 72, 8, 64, 24}));
  }
}

// Opened, the panels come under the tab and the board gives them room
TEST(DockLayoutTest, AFoldedDockOpensUnderItsTab) {
  const DockLayout layout = dockIn({1000, 800}, DockPlan{}, true);
  EXPECT_EQ(layout.panels[0], (Rect{1000 - 328, 40, 320, 240}));
  EXPECT_EQ(layout.board, (Rect{0, 0, 1000 - 336, 800}));
}

// The tab goes under what the app keeps in the board's top right corner
// (its HUD's), the panels under the tab when it's opened
TEST(DockLayoutTest, TheTabGoesUnderTheAppsCorner) {
  const DockPlan plan{.cornerKept = 104};
  const DockLayout folded = dockIn({1000, 600}, plan);
  EXPECT_EQ(folded.tab, (Rect{1000 - 72, 112, 64, 24}));
  const DockLayout open = dockIn({1000, 600}, plan, true);
  EXPECT_EQ(open.panels[0].y, 112 + 24 + 8);
}

TEST(DockLayoutTest, APressFindsItsPanel) {
  const DockPlan plan{.panels = {{320, 240}, {200, 100}}};
  const DockLayout layout = dockIn({1440, 900}, plan);
  EXPECT_EQ(panelAt(layout, 1200, 100), 0);
  EXPECT_EQ(panelAt(layout, 1300, 300), 1);
  EXPECT_EQ(panelAt(layout, 1150, 300), std::nullopt); // (beside the narrower one)
  EXPECT_EQ(panelAt(layout, 500, 500), std::nullopt);  // (the board)
}

TEST(DockLayoutTest, TheUiSizesNames) {
  EXPECT_EQ(uiSizeNamed("1"), 1);
  EXPECT_EQ(uiSizeNamed("2"), 2);
  EXPECT_EQ(uiSizeNamed("3"), std::nullopt);
  EXPECT_EQ(uiSizeNamed(""), std::nullopt);
}
