#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/DesignScale.hpp>
#include <CosmicHex/Handheld/Discovery.hpp>
#include <CosmicHex/Handheld/GameWords.hpp>

#include <ScratchPadd/Motion/Motion.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace CosmicHex::Handheld::Discovery {

namespace {

// What a find gives the player who found it (Rules.cpp: every one earns
// an explorer badge besides)
std::string givesOf(Find find, const Settings &settings) {
  switch (find) {
  case Find::Nothing:
    return "Empty: an explorer badge";
  case Find::Salvage:
    return "Take " + std::to_string(settings.salvageResources) + " resources";
  case Find::Ruins:
    return "+" + std::to_string(settings.ruinsBadges + 1) + " badges";
  case Find::AlienStation:
    return "Trade " + std::to_string(settings.alienRate) + " for 1 here";
  case Find::PirateHideout:
    return "Steal from each player";
  }
  return "";
}

// A part's progress: 0 before `from`, 1 after `from + length`
float part(float seconds, float from, float length) {
  return std::clamp((seconds - from) / length, 0.0f, 1.0f);
}

} // namespace

std::vector<Found> between(const State &before, const State &after) {
  std::vector<Found> found;
  const int by = before.turn;
  for (std::size_t i = 0; i < after.planets.size() && i < before.planets.size(); ++i) {
    const Planet &planet = after.planets[i];
    if (!planet.flipped || before.planets[i].flipped)
      continue;
    Found f{.hex = planet.hex,
            .planet = true,
            .faceDown = Art::Face::PlanetFaceDown,
            .face = faceOf(planet),
            .number = chipOf(planet),
            .by = by,
            .name = std::string(GameWords::of(planet.kind))};
    f.gives = givesResources(planet.kind)
                  ? std::string(GameWords::resource(static_cast<std::size_t>(planet.kind))) +
                        " on a " + std::to_string(planet.number)
                  : "No resource: an explorer badge";
    found.push_back(std::move(f));
  }
  for (std::size_t i = 0; i < after.zone.size() && i < before.zone.size(); ++i) {
    const ZoneSite &site = after.zone[i];
    if (!site.flipped || before.zone[i].flipped)
      continue;
    found.push_back(
        {.hex = site.hex,
         .planet = false,
         .faceDown = Art::Face::FindFaceDown,
         .face = faceOf(site),
         .by = by,
         .name = std::string(GameWords::of(site.find)),
         .gives = givesOf(site.find, after.settings),
         .choiceAfter = site.find == Find::Salvage && after.settings.salvageResources > 0});
  }
  return found;
}

Moment at(float seconds, const Beats &b) {
  using ScratchPadd::Motion::along;
  using ScratchPadd::Motion::Curve;
  const float turnFrom = b.up;
  const float chipFrom = turnFrom + b.turn;
  const float downFrom = b.toDown();
  const float fadeFrom = downFrom + b.down;
  // The lift: a dip into the board over its first fifth (the wind-up),
  // then up, gently
  const float lift = part(seconds, 0, b.up);
  constexpr float kDip = 0.06f;
  const float windUp = b.liftsOff() / b.up;
  const float up = lift < windUp ? -kDip * std::sin(kPi * lift / windUp)
                                 : along(Curve::Gentle, (lift - windUp) / (1 - windUp));
  return {.up = up,
          .turn = along(Curve::Gentle, part(seconds, turnFrom, b.turn)),
          .chip = along(Curve::Settle, part(seconds, chipFrom, b.chip)),
          .down = along(Curve::Settle, part(seconds, downFrom, b.down)),
          .fade = part(seconds, fadeFrom, b.fade),
          .named = part(seconds, chipFrom, b.wordsIn),
          .numbered = part(seconds, chipFrom + b.chip, b.wordsIn),
          .sinceFaceUp = seconds - (turnFrom + b.turn / 2),
          .sinceNumber = seconds - (chipFrom + b.chip),
          .back = seconds >= fadeFrom,
          .done = seconds >= b.seconds()};
}

} // namespace CosmicHex::Handheld::Discovery
