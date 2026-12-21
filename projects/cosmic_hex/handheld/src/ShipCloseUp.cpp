// ShipCloseUp.cpp - a ship's move made a moment (ShipCloseUp.hpp)
#include <CosmicHex/Handheld/ShipCloseUp.hpp>

#include <CosmicHex/Handheld/BoardMotion.hpp>

#include <algorithm>

namespace CosmicHex::Handheld {

ShipCloseUp ShipCloseUp::closeUp(double cameraSeconds, bool leadIn) {
  return {.lead = leadIn ? std::clamp(cameraSeconds, kLeastLead, kMostLead) : 0,
          .flight = kFlight,
          .hold = kBeat,
          .watched = true};
}

double ShipCloseUp::boardMoving() const {
  return std::max(seconds(),
                  lead + std::max(flight + kSecondsChipDrop, BoardMotion::kLandingEnds * flight));
}

float ShipCloseUp::flightAt(double elapsed) const {
  return static_cast<float>(std::max(0.0, elapsed - lead) / flight);
}

} // namespace CosmicHex::Handheld
