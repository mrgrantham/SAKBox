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

// While the app wants its touch screen read (Cosmic Hex's results), it goes
// over the board's middle at the UI size, its place in the dock left empty
// and the other panels where they were
TEST(DockLayoutTest, TheTouchScreenOverTheBoard) {
  const DockPlan plan{.panels = {{320, 240}, {320, 168}}, .uiSize = 2, .touchOverBoard = true};
  const DockLayout layout = dockIn({2560, 1440}, plan);
  const int board = 2560 - 656;
  EXPECT_EQ(layout.board, (Rect{0, 0, board, 1440}));
  EXPECT_EQ(layout.panels[0], (Rect{(board - 640) / 2, (1440 - 480) / 2, 640, 480}));
  EXPECT_EQ(layout.panels[1],
            dockIn({2560, 1440}, DockPlan{.panels = plan.panels, .uiSize = 2}).panels[1]);
  EXPECT_EQ(panelAt(layout, board / 2, 720), 0); // (touched there)
}

// Where the board's too small for it, it stays in the dock; folded away, it
// comes over the window's middle
TEST(DockLayoutTest, TheTouchScreenOverASmallBoard) {
  const DockPlan plan{.uiSize = 2, .touchOverBoard = true};
  const DockLayout docked = dockIn({1200, 800}, plan); // (the board 544 points across)
  EXPECT_EQ(docked.panels[0], (Rect{1200 - 8 - 640, 8, 640, 480}));
  const DockLayout folded = dockIn({900, 600}, DockPlan{.touchOverBoard = true});
  EXPECT_EQ(folded.panels[0], (Rect{(900 - 320) / 2, (600 - 240) / 2, 320, 240}));
}

// A window opens at UI size 2 on a screen of a 27-inch display's size or
// more (its work area: less the menu bar and the Dock), at 1 on smaller
// ones; a new window at 2 is big enough that the board is still twice a
// 3DS's screen across at that size, and fits such a screen
TEST(DockLayoutTest, TheUiSizeByTheScreen) {
  EXPECT_EQ(uiSizeFor({2560, 1415}), 2); // (a 27-inch display, the Dock hidden)
  EXPECT_EQ(uiSizeFor({2560, 1345}), 2); // (...the Dock along its foot)
  EXPECT_EQ(uiSizeFor({3008, 1667}), 2); // (a 32-inch display)
  EXPECT_EQ(uiSizeFor({1512, 949}), 1);  // (a 14-inch MacBook Pro)
  EXPECT_EQ(uiSizeFor({2056, 1290}), 1); // (a 16-inch at its most)
  EXPECT_EQ(uiSizeFor({1920, 1055}), 1); // (a 4K display at its default)
  const Size two = newWindowSize(2);
  EXPECT_LE(two.width, kRoomForUiSizeTwo.width);
  EXPECT_LE(two.height, kRoomForUiSizeTwo.height);
  const DockLayout layout = dockIn(two, DockPlan{.uiSize = 2});
  EXPECT_FALSE(layout.folded);
  EXPECT_GE(layout.board.width / 2, 2 * 400);
  EXPECT_EQ(newWindowSize(1), (Size{1280, 800}));
}

TEST(DockLayoutTest, TheUiSizesNames) {
  EXPECT_EQ(uiSizeNamed("1"), 1);
  EXPECT_EQ(uiSizeNamed("2"), 2);
  EXPECT_EQ(uiSizeNamed("3"), std::nullopt);
  EXPECT_EQ(uiSizeNamed(""), std::nullopt);
}
