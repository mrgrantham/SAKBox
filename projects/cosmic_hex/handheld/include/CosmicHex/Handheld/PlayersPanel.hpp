// PlayersPanel.hpp - the other players at a glance, a row each: a
// desktop's dock shows it under the touch panel (BottomScreen::Panel::
// Players). Each row is drawn in the game's own pictures, as another
// player's panel over the board (drawOtherPlayer) and the HUD draw them:
// the name in their colour and their points as the HUD's dashes; their
// resource cards and action cards face down in the cards' backs, as tall
// as the row; their explorer badges as the HUD's; their ships as the map's
// darts, their stations and colonies as the board's boxes seen from the
// side. Every group but the badges has its count beside it. Only
// what everyone may see: how many cards, never which. The row of the
// player whose turn it is is outlined, as the HUD's points bars are.
//
//   CardSprites backs(0); // (sized by the layout as it's drawn)
//   drawPlayersPanel(canvas, others, names, state.turn, state.settings.winPoints, backs);
#pragma once

#include <CosmicHex/Handheld/ChoiceScreens.hpp>
#include <CosmicHex/Handheld/OtherPlayers.hpp>
#include <CosmicHex/Handheld/PlayerNames.hpp>
#include <CosmicHex/Handheld/TextMeasure.hpp>

#include <array>
#include <cstddef>
#include <vector>

namespace CosmicHex::Handheld {

// Where everything goes on a panel `width` x `height`: the heading, a
// row for each other player however many play, and within every row (from
// its top left) the name, the points' dashes and their count on the first
// line, the badges and each piece with its count on the second, and at the
// right the two hands, the row's height, each with its count; in columns
// that line up from row to row
struct PlayersPanelLayout {
  using Box = ChoiceScreens::Box;
  static constexpr int kRows = kMaxPlayers - 1;
  // (more held: four, the count says how many; none held: one, greyed)
  static constexpr int kBacksFanned = 4;
  enum Group { Resources, Actions, Badges, Ships, Stations, Colonies };
  static constexpr std::size_t kGroups = Colonies + 1;
  ScratchPadd::Scene::LineBox heading;
  std::array<Box, kRows> rows;
  Box name, dashes, points;
  std::array<Box, kGroups> pictures, counts; // (the badges' count: none, an empty box)
  int cardWidth = 0, cardHeight = 0;
  float fanStep = 0;
  float strip = 0; // (the player's colour down the row's left edge)
  // `box` (one of a row's) where it is in row `row`
  Box inRow(int row, const Box &box) const;
};
PlayersPanelLayout playersPanelLayout(int width, int height, TextMeasure measure = {});

// The panel, for `others` (in turn order from the one after you; the
// first kRows) with `turn` the player whose turn it is, out of a target of
// `winPoints`; `backs` resized to the layout's cards
void drawPlayersPanel(Canvas &canvas, const std::vector<PlayerView> &others,
                      const PlayerNames &names, int turn, int winPoints, CardSprites &backs);

// What the panel shows, as numbers: the same while nothing it shows has
// changed (a docked panel is drawn again only when it has)
std::vector<int> playersPanelKey(const std::vector<PlayerView> &others, int turn, int winPoints);

} // namespace CosmicHex::Handheld
