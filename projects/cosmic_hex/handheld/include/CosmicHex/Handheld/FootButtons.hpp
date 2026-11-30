// FootButtons.hpp - the buttons at the foot of a touch-panel screen, in
// one place and one look on every screen (the choosing screens, the setup,
// the settings): Back at the left, the green one that goes ahead at the
// right (Build, Take, Steal, Play, Keep, Trade, Accept; the setup's
// Start), and a third between them (the trade room's Decline). Their
// places follow the screen's width (a DS's pixels, in proportion on a
// 3DS), so a touch finds them the same way on both.
//
//   panel.set({FootButtons::back(width, kBack), FootButtons::go(width, kGo, "Start")});
//   if (FootButtons::backArea(width).contains(x, y)) ...
#pragma once

#include <CosmicHex/Handheld/Palette.hpp>

#include <ScratchPadd/Buttons/Buttons.hpp>

#include <string>
#include <string_view>

namespace CosmicHex::Handheld::FootButtons {

using Area = ScratchPadd::Buttons::Area;
using Button = ScratchPadd::Buttons::Button;
using Colour = ScratchPadd::Buttons::Colour;

// The go-ahead's green, filled and edged
inline constexpr Colour kGo{42, 90, 58, 255};
inline constexpr Colour kGoEdge{79, 191, 122, 255};

// The other buttons on the menus' screens (the settings', How to play's,
// who's playing), in one look
inline const ScratchPadd::Buttons::Style kMenuButtons{.face = {31, 42, 64, 255},
                                                      .edge = {58, 74, 106, 255},
                                                      .words = Palette::kWords,
                                                      .focus = Palette::kHighlight};

// Where each goes on a screen `width` wide
Area backArea(int width);
Area goArea(int width);
Area middleArea(int width);

// Back (or another word in its place), in the screen's own colours
Button back(int width, int id, std::string_view label = "Back");
// The green one that goes ahead; not yet `ready`, dimmed in the screen's
// own colours
Button go(int width, int id, std::string_view label, bool ready = true);

} // namespace CosmicHex::Handheld::FootButtons
