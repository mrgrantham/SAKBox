// BadgeShape.hpp - an explorer badge's shape, the same wherever it's
// drawn (the HUD's and another player's panel over the board: Hud's
// drawBadge; the docked other players: PlayersPanel): earned, a yellow star
// inside a yellow hexagon's outline; not yet, the slot's dim outline.
// `radius` is the hexagon's, middle to corner (pointy-topped).
//
//   for (const BadgeTriangle &t : badgeStarTriangles(x, y, radius))
//     canvas.fillTriangle(t.ax, t.ay, t.bx, t.by, t.cx, t.cy, Palette::kHighlight);
#pragma once

#include <ScratchPadd/Scene/Types.hpp>

#include <array>

namespace CosmicHex::Handheld {

inline constexpr ScratchPadd::Scene::Colour kEmptyBadge{90, 100, 120};

struct BadgeCorner {
  float x, y;
};
// The badge's star: its ten corners, the points and the inner corners in
// turn, from its top point round
std::array<BadgeCorner, 10> badgeStar(float x, float y, float radius);

// ...drawn as triangles from its middle: each point two, to it from the
// inner corners either side
struct BadgeTriangle {
  float ax, ay, bx, by, cx, cy;
};
std::array<BadgeTriangle, 10> badgeStarTriangles(float x, float y, float radius);

} // namespace CosmicHex::Handheld
