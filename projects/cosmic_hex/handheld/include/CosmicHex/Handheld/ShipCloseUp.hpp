// ShipCloseUp.hpp - a ship's move made a moment: its timeline on the board.
// The camera (CameraRig, aimed by GameShows) comes close to the ship
// first, the ship takes off once it's nearly there, flies with a rocket's
// weight (BoardMotion: slow to start, building speed, a soft landing) and
// lands, and the board holds a beat on it before what it turned over is
// shown. Anticipation, the action and the reaction, each given enough time
// "(but no more)" (Lasseter, "Principles of Traditional Animation Applied
// to 3D Computer Animation", 2.2 Timing and 2.3 Anticipation, pp. 37-38).
// The camera's own way back isn't part of it: the table goes on while the
// camera lingers and eases out.
//
// A move with no close-up (nothing flies, the Zoom setting leaves it out,
// Animations Off) is the board's usual one: the pieces at once, for
// kSecondsAnimating, the camera where it is.
//
//   const ShipCloseUp closeUp = ShipCloseUp::watched(rig.secondsToFrame(...));
//   motion.ship(i, closeUp.flightAt(elapsed))   // BoardMotion's t
//   closeUp.boardMoving()                       // the table held till then
#pragma once

#include <CosmicHex/Handheld/ShowTimes.hpp>

namespace CosmicHex::Handheld {

struct ShipCloseUp {
  // (seconds, on the game's clock: the camera on its way in before the
  // ship flies, the flight, and the beat on the landed ship)
  double lead = 0, flight = kSecondsAnimating, hold = 0;
  // Whether the camera comes close for it (CameraRig)
  bool watched = false;

  // A ship's flight, watched close: a little slower than the board's usual
  // move, for the weight of a rocket lifting off (it was 0.7 s for yours
  // and 0.45 s for another's, the user's: "a little slower to convey the
  // weight of accelerating a large rocket")
  static constexpr double kFlight = 0.95;
  // The beat on the landed ship (its puff of dust rises in it)
  static constexpr double kBeat = 0.2;
  // The camera's way in, from how long it needs (CameraRig::secondsToFrame):
  // never less than a moment to point the eye at the ship, never more than
  // the slowest zoom from the whole board
  static constexpr double kLeastLead = 0.35, kMostLead = 0.9;

  // A move with no close-up
  static ShipCloseUp none() { return {}; }
  // A move watched close, the camera needing `cameraSeconds` to come to
  // the ship; `leadIn` false: none at all, the ship off at once and the
  // camera catching it up (Bots: Quick, adding no waiting)
  static ShipCloseUp closeUp(double cameraSeconds, bool leadIn = true);

  // The whole move, from the camera setting off to the beat's end
  double seconds() const { return lead + flight + hold; }
  // How long the board moves: the move, and anything the flight brings
  // settling after it (a chip dropping, a building's dust)
  double boardMoving() const;
  // How far through its flight the move is `elapsed` seconds in
  // (BoardMotion's t): 0 until the camera's there, 1 as it lands, and on
  // past 1 while what landed settles
  float flightAt(double elapsed) const;
  // How long since the ship landed (negative: still to land)
  double sinceLanded(double elapsed) const { return elapsed - lead - flight; }
};

} // namespace CosmicHex::Handheld
