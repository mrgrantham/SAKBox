// A console app's own layout on a desktop (DockLayout): the board beside
// the dock, the panels down its right edge at the UI size, several stacked
// as the plan lists them, and folding below the plan's size into a tab
// that opens them over the board's edge
#include <ScratchPadd/ConsoleScreens/DockLayout.hpp>

#include <gtest/gtest.h>

#include <utility>
#include <vector>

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

// An app's corner drawn bigger on a wider board (Cosmic Hex's HUD on a
// desktop) reaches further down: the tab goes as much lower, the corner
// as it is on a board no wider than where it starts growing
TEST(DockLayoutTest, TheAppsCornerGrowsWithTheBoard) {
  EXPECT_EQ(cornerKeptOn(52, 552, 400), 52);
  EXPECT_EQ(cornerKeptOn(52, 552, 552), 52);
  EXPECT_EQ(cornerKeptOn(52, 552, 1104), 104);
  EXPECT_EQ(cornerKeptOn(52, 552, 1000), 95); // (52 x 1000 / 552 = 94.2, whole units below it)
  EXPECT_EQ(cornerKeptOn(52, 0, 1104), 52);   // (never bigger)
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

// A panel after the first that would run past the window's foot is cut
// short there, in whole pixels, its top part shown; with less than
// leastShown pixels' room it's left out, and the touch screen never is
TEST(DockLayoutTest, APanelPastTheFootIsCutShortOrLeftOut) {
  const DockPlan plan{.panels = {{320, 240}, {320, 152}, {320, 168}}, .uiSize = 2};
  const DockLayout cut = dockIn({1440, 900}, plan); // (840 points down to the log's top)
  EXPECT_EQ(cut.panels[1], (Rect{1440 - 648, 496, 640, 304}));
  EXPECT_EQ(cut.panels[2], (Rect{1440 - 648, 808, 640, 84})); // (42 of its 168 pixels)
  const DockLayout gone = dockIn({1440, 850}, plan);
  EXPECT_TRUE(gone.panels[2].empty());
  EXPECT_EQ(panelAt(gone, 1000, 830), std::nullopt);
  const DockLayout small = dockIn({1200, 400}, DockPlan{.panels = plan.panels}, true);
  EXPECT_EQ(small.panels[0].height, 240); // (opened over a small window)
}

// A panel with no size (hidden by the app for now: Cosmic Hex's other
// players and log on its title) is left out and takes no room, the ones
// under it moving up
TEST(DockLayoutTest, APanelWithNoSizeIsLeftOut) {
  const DockLayout all =
      dockIn({1440, 900}, DockPlan{.panels = {{320, 240}, {320, 152}, {320, 168}}});
  const DockLayout hidden = dockIn({1440, 900}, DockPlan{.panels = {{320, 240}, {}, {320, 168}}});
  EXPECT_EQ(hidden.board, all.board);
  EXPECT_TRUE(hidden.panels[1].empty());
  EXPECT_EQ(hidden.panels[2].y, all.panels[1].y);
  EXPECT_EQ(panelAt(hidden, 1440 - 100, all.panels[1].y + 4), std::optional<int>(2));
  const DockLayout none = dockIn({1440, 900}, DockPlan{.panels = {{320, 240}, {}, {}}});
  EXPECT_EQ(none.panels[0], all.panels[0]);
  EXPECT_TRUE(none.panels[1].empty() && none.panels[2].empty());
}

// Cosmic Hex's dock (the touch panel, the other players, the log) in the
// desktop's usual windows: every panel in the window, none over another or
// the board, the other players whole wherever it's shown; folded below
// 1100 x 700, all of it behind the tab
TEST(DockLayoutTest, TheOtherPlayersBetweenTheTouchPanelAndTheLog) {
  const std::vector<Size> panels{{320, 240}, {320, 152}, {320, 168}};
  const std::vector<std::pair<Size, int>> windows{
      {{1440, 900}, 1}, {{1440, 900}, 2}, {{2560, 1440}, 1}, {{2560, 1440}, 2},
      {{1280, 800}, 1}, {{2304, 1240}, 2}}; // (and a new window's at each UI size)
  for (const auto &[window, ui] : windows) {
    const DockLayout layout = dockIn(window, DockPlan{.panels = panels, .uiSize = ui});
    ASSERT_FALSE(layout.folded);
    const Rect all{0, 0, window.width, window.height};
    EXPECT_EQ(layout.panels[1].height, 152 * ui) << window.width << " at " << ui;
    for (std::size_t i = 0; i < layout.panels.size(); ++i) {
      const Rect &p = layout.panels[i];
      if (p.empty())
        continue;
      EXPECT_TRUE(all.contains(p.x, p.y) && all.contains(p.x + p.width - 1, p.y + p.height - 1))
          << i << " at " << window.width << " ui " << ui;
      EXPECT_GE(p.x, layout.board.width);
      for (std::size_t j = i + 1; j < layout.panels.size(); ++j)
        EXPECT_TRUE(layout.panels[j].empty() || layout.panels[j].y >= p.y + p.height) << i << j;
    }
    // (the log whole wherever there's room for all three)
    if (window.height >= 8 + (240 + 8 + 152 + 8 + 168 + 8) * ui) {
      EXPECT_EQ(layout.panels[2].height, 168 * ui);
    }
  }
  const DockLayout folded = dockIn({1000, 650}, DockPlan{.panels = panels});
  EXPECT_TRUE(folded.folded);
  for (const Rect &p : folded.panels)
    EXPECT_TRUE(p.empty());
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
