// ShipCloseUp.hpp - a ship's move made a moment (the owner's): the camera
// eases toward the moving ship, follows it as it flies, holds a beat as it
// lands and eases back to where it was, slow in and slow out (Lasseter,
// "Principles of Traditional Animation Applied to 3D Computer Animation":
// 2.2 Timing, 2.7 Slow in and out). Your own moves are the moments, about
// a second and three quarters; a bot's or another person's is quick, under half a
// second, the camera only leaning toward it as it flies (Schell, The Art
// of Game Design 2nd ed. ch. 16, Lens #68: Moments: the few that matter
// made as strong as they can be, not every one).
//
// It's a move's timeline on the board, a ship flying or not: when the
// pieces start (after the camera's way in), how long their flight takes,
// and when the board is still again. A move without a close-up (nothing
// flies, the setting's off) is the board's usual one: the pieces at once,
// for kSecondsAnimating, the camera where it is.
//
//   const ShipCloseUp closeUp = ShipCloseUp::yours();     // (others(), none())
//   motion.ship(i, closeUp.flightAt(elapsed))              // BoardMotion's t
//   camera = closeUp.camera(game, shipAt, elapsed)         // over the game's own
//   closeUp.boardMoving()                                  // the table held till then
#pragma once

#include <CosmicHex/Handheld/ShowTimes.hpp>

#include <ScratchPadd/Scene/Types.hpp>

namespace CosmicHex::Handheld {

struct ShipCloseUp {
  // (seconds: the camera on its way in before the ship flies, the flight,
  // the camera on the landed ship, and on its way back)
  double lead = 0, flight = kSecondsAnimating, hold = 0, back = 0;
  // How near the camera comes: 0 it stays, 1 the whole way (kCloser of
  // the distance, the ship in the middle)
  float nearest = 0;
  static constexpr float kCloser = 0.5f;

  // A move with no close-up; your own ship's; another's (a bot's, or
  // another person's: leaning in and out over its flight)
  static ShipCloseUp none() { return {}; }
  // (yours eases in over 0.45 s and back over 0.4: at 0.3 s each, half
  // the way and twice as close, it lunged)
  static ShipCloseUp yours() {
    return {.lead = 0.45, .flight = 0.7, .hold = 0.2, .back = 0.4, .nearest = 1};
  }
  static ShipCloseUp others() { return {.flight = 0.45, .nearest = 0.35f}; }

  // The whole move, the camera back where it was
  double seconds() const { return lead + flight + hold + back; }
  // How long the board moves: the close-up, and anything the flight
  // brings settling after it (a chip dropping, a building's dust)
  double boardMoving() const;
  // How far through its flight the move is `elapsed` seconds in
  // (BoardMotion's t): 0 until the camera's there, 1 as it lands, and on
  // past 1 while what landed settles
  float flightAt(double elapsed) const;
  // How long since the ship landed (negative: still to land)
  double sinceLanded(double elapsed) const { return elapsed - lead - flight; }
  // How near the camera is `elapsed` seconds in: 0 (the game's own) to
  // `nearest`
  float nearness(double elapsed) const;
  // `game`, the game's camera, brought nearer `ship` (a point on the
  // board) as far as it is `elapsed` seconds in: its eye and target slid
  // toward the ship and closer, looking the same way
  ScratchPadd::Scene::Camera camera(const ScratchPadd::Scene::Camera &game,
                                    ScratchPadd::Scene::Vector3 ship, double elapsed) const;
};

} // namespace CosmicHex::Handheld
