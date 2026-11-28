#include <CosmicHex/Handheld/BoardFocus.hpp>

#include <array>
#include <deque>

namespace CosmicHex::Handheld::BoardFocus {

std::optional<std::size_t> step(const std::vector<Target> &targets, HexGrid::Point from,
                                Direction direction) {
  std::vector<ScratchPadd::Buttons::Point> points;
  points.reserve(targets.size());
  for (const Target &target : targets)
    points.push_back({target.at.x, target.at.y});
  return ScratchPadd::Buttons::nearestToward({from.x, from.y}, direction, points);
}

std::optional<Direction> towards(const std::vector<Target> &targets, HexGrid::Point from,
                                 std::size_t goal) {
  if (goal >= targets.size())
    return std::nullopt;
  constexpr std::array kDirections{Direction::Up, Direction::Down, Direction::Left,
                                   Direction::Right};
  // (breadth first: each target reached, with the first press on the way)
  std::vector<std::optional<Direction>> first(targets.size());
  std::deque<std::size_t> next;
  for (const Direction direction : kDirections)
    if (const auto to = step(targets, from, direction); to && !first[*to]) {
      first[*to] = direction;
      next.push_back(*to);
    }
  while (!next.empty() && !first[goal]) {
    const std::size_t at = next.front();
    next.pop_front();
    for (const Direction direction : kDirections)
      if (const auto to = step(targets, targets[at].at, direction); to && !first[*to]) {
        first[*to] = first[at];
        next.push_back(*to);
      }
  }
  return first[goal];
}

} // namespace CosmicHex::Handheld::BoardFocus
