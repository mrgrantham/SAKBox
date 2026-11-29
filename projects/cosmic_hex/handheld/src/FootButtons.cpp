#include <CosmicHex/Handheld/FootButtons.hpp>

#include <optional>

namespace CosmicHex::Handheld::FootButtons {

namespace {
// A DS's pixels, scaled to the screen
float scaleOf(int width) { return static_cast<float>(width) / 256.0f; }
// Each button's place: its left, at the foot, all the same size
Area at(int width, float left) {
  const float k = scaleOf(width);
  return {left * k, 168 * k, 56 * k, 21 * k};
}
} // namespace

Area backArea(int width) { return at(width, 4); }
Area goArea(int width) { return at(width, 196); }
Area middleArea(int width) { return at(width, 100); }

Button back(int width, int id, std::string_view label) {
  return {.id = id, .area = backArea(width), .label = std::string(label)};
}

Button go(int width, int id, std::string_view label, bool ready) {
  return {.id = id,
          .area = goArea(width),
          .label = std::string(label),
          .usable = ready,
          .face = ready ? std::optional(kGo) : std::nullopt,
          .edge = ready ? std::optional(kGoEdge) : std::nullopt};
}

} // namespace CosmicHex::Handheld::FootButtons
