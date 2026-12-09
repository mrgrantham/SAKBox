// BoardPick.hpp - the 3D board under a point on the screen: a ray from
// the camera through it met with the board's plane, and the spot there (a
// hex and its nearest corner, as the flat map's BoardPicture::at gives a
// touch), so a click on the 3D board is a touch there; and what to say of
// the hex under the mouse (a tile's kind, resource, number and odds).
// Desktops' (a console's stylus touches the map), but plain maths, tested
// on the Mac.
//
//   if (const auto point = BoardPick::onBoard(camera, width, height, x, y))
//     if (const auto spot = BoardPick::spotAt(*point)) ...
#pragma once

#include <CosmicHex/Handheld/BoardPicture.hpp>
#include <CosmicHex/Rules.hpp>
#include <HexGrid/Layout.hpp>
#include <ScratchPadd/Scene/Types.hpp>

#include <optional>
#include <string>

namespace CosmicHex::Handheld::BoardPick {

// Where the ray from `camera` through (x, y) on a screen `width` x
// `height` (from its top left) meets the board's plane, in the board's
// units across (its x) and down (its z); none if it points away from it
std::optional<HexGrid::Point> onBoard(const ScratchPadd::Scene::Camera &camera, float width,
                                      float height, float x, float y);

// The spot at a point on the board (BoardPicture::spotNear, in the 3D
// board's layout: BoardPieces)
std::optional<BoardPicture::Spot> spotAt(HexGrid::Point point);

// What to say of the hex under the mouse: a tile's kind, what it gives,
// its number and the dice's odds of it ("Gas giant: Fuel on 6, 5 in 36");
// a tile not yet turned over; a home; a deep-space site and what was found
// there. Nothing for empty space
std::optional<std::string> wordsFor(const State &state, Hex hex);

} // namespace CosmicHex::Handheld::BoardPick
