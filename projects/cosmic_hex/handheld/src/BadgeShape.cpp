#include <CosmicHex/Handheld/BadgeShape.hpp>

#include <CosmicHex/Handheld/DesignScale.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace CosmicHex::Handheld {

std::array<BadgeCorner, 10> badgeStar(float x, float y, float radius) {
  // (inside the hexagon's inner circle, clear of its 1-point outline; its
  // inner corners half way out: fat, so it reads as a star when small)
  const float outer = std::max(0.0f, radius * std::cos(kPi / 6) - 1.5f), inner = 0.5f * outer;
  std::array<BadgeCorner, 10> points{};
  for (std::size_t i = 0; i < points.size(); ++i) {
    const float a = -kPi / 2 + static_cast<float>(i) * kPi / 5; // (from the top, clockwise)
    const float r = i % 2 == 0 ? outer : inner;
    points[i] = {x + r * std::cos(a), y + r * std::sin(a)};
  }
  return points;
}

std::array<BadgeTriangle, 10> badgeStarTriangles(float x, float y, float radius) {
  const std::array<BadgeCorner, 10> star = badgeStar(x, y, radius);
  std::array<BadgeTriangle, 10> triangles{};
  for (std::size_t i = 0; i < star.size(); i += 2) {
    const BadgeCorner &before = star[(i + star.size() - 1) % star.size()], &tip = star[i],
                      &after = star[i + 1];
    triangles[i] = {x, y, before.x, before.y, tip.x, tip.y};
    triangles[i + 1] = {x, y, tip.x, tip.y, after.x, after.y};
  }
  return triangles;
}

} // namespace CosmicHex::Handheld
