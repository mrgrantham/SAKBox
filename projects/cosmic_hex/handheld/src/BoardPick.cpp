// BoardPick.cpp - the 3D board under a point on the screen (BoardPick.hpp)
#include <CosmicHex/Handheld/BoardPick.hpp>

#include <CosmicHex/Handheld/GameWords.hpp>
#include <CosmicHex/Handheld/Platform.hpp>

#include <cmath>
#include <cstdlib>

// (a desktop's alone: a console's program leaves it out, the DS's memory
// being near full; Platform.hpp's COSMIC_HEX_DESKTOP)
#if defined(COSMIC_HEX_DESKTOP)

namespace CosmicHex::Handheld::BoardPick {

namespace Scene = ScratchPadd::Scene;

std::optional<HexGrid::Point> onBoard(const Scene::Camera &camera, float width, float height,
                                      float x, float y) {
  if (width <= 0 || height <= 0)
    return std::nullopt;
  // The ray: forward, plus right and up as far across the view as the point
  const Scene::Vector3 forward = (camera.target - camera.eye).normalised();
  const Scene::Vector3 right = forward.cross(camera.up).normalised();
  const Scene::Vector3 up = right.cross(forward);
  const float tall = std::tan(static_cast<float>(camera.fieldOfView) * 3.14159265f / 360);
  const float across = (2 * x / width - 1) * tall * width / height;
  const float down = (1 - 2 * y / height) * tall;
  const Scene::Vector3 ray = forward + right * across + up * down;
  // ...met with the plane y = 0, ahead of the eye
  if (std::abs(static_cast<float>(ray.y)) < 1e-6f)
    return std::nullopt;
  const float t = -static_cast<float>(camera.eye.y) / static_cast<float>(ray.y);
  if (t <= 0)
    return std::nullopt;
  const Scene::Vector3 at = camera.eye + ray * t;
  return HexGrid::Point{static_cast<float>(at.x), static_cast<float>(at.z)};
}

std::optional<BoardPicture::Spot> spotAt(HexGrid::Point point) {
  return BoardPicture::spotNear(HexGrid::Layout{}, point);
}

std::optional<std::string> wordsFor(const State &state, Hex hex) {
  for (const Planet &planet : state.planets) {
    if (planet.hex != hex)
      continue;
    if (planet.homeOf >= 0)
      return std::string("A home");
    if (!planet.flipped)
      return std::string("Not yet discovered");
    if (planet.kind == PlanetKind::Home)
      return std::string("A home, exhausted");
    std::string words(GameWords::of(planet.kind));
    if (givesResources(planet.kind))
      words += std::string(": ") + std::string(GameWords::of(static_cast<Resource>(planet.kind)));
    if (planet.number > 0) {
      // (the ways two dice make it, of 36)
      const int ways = 6 - std::abs(7 - planet.number);
      words += " on " + std::to_string(planet.number) + ", " + std::to_string(ways) + " in 36";
    }
    return words;
  }
  for (const ZoneSite &site : state.zone)
    if (site.hex == hex)
      return site.flipped ? std::string(GameWords::of(site.find))
                          : std::string("Deep space: not yet explored");
  return std::nullopt;
}

} // namespace CosmicHex::Handheld::BoardPick

#endif // defined(COSMIC_HEX_DESKTOP)
