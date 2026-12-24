// ShowCamera.hpp - the board's show camera as the shows aim it: the rig
// (CameraRig) on its own clock, real seconds at the Animations setting's
// pace, close to a ship flying close up and held there a moment after it
// lands (for a next move to pan to or a ship to be picked), else close to a
// ship you've picked, not as low (low is for watching a move, not for
// choosing one), else back to the game's own camera. GameShows says what
// flies; the camera works out where it looks.
//
//   ShowCamera camera(start);
//   if (camera.advance(now, rateOf(animations), animations == Animations::Off))
//     view = camera.over(game, flying);  // (flying: the ship flying close up, if one is)
//   camera.pick(at);                     // a ship you've picked (std::nullopt: none)
//   camera.release();                    // back now, unless you've picked a ship
#pragma once

#include <CosmicHex/Handheld/CameraRig.hpp>
#include <ScratchPadd/GameClock.hpp>
#include <ScratchPadd/Scene/Types.hpp>

#include <optional>

namespace CosmicHex::Handheld {

class ShowCamera {
public:
  using RealClock = ScratchPadd::GameClock::RealClock;

  // How long the camera stays close after a ship lands (seconds)
  static constexpr double kSecondsHeldClose = 1;

  explicit ShowCamera(RealClock::time_point start) : stepped_(start) {}

  // A ship flying close up this frame: where it is, on the board's plane
  // under it, and whether it's yet to land
  struct Flying {
    ScratchPadd::Scene::Vector3 at{};
    bool landing = false;
  };

  // The camera's clock moved on to now, at `rate` (a long frame counts
  // as at most CameraRig::kLongestStep): false with `off` (Animations
  // Off, no shows), the rig at rest and the camera the game's
  bool advance(RealClock::time_point now, double rate, bool off);
  // After advance: the rig aimed (at `flying`, the ship picked or the
  // game's own), stepped and laid over `game`
  ScratchPadd::Scene::Camera over(const ScratchPadd::Scene::Camera &game,
                                  const std::optional<Flying> &flying);

  void pick(std::optional<ScratchPadd::Scene::Vector3> at) { picked_ = at; }
  void release() { heldUntil_ = -1; }
  // (a game stopped: the rig at rest, nothing picked or held)
  void stop() {
    rig_.rest();
    picked_.reset();
    heldUntil_ = -1;
  }
  const CameraRig &rig() const { return rig_; }

private:
  std::optional<CameraRig::Close> aim(const std::optional<Flying> &flying);

  CameraRig rig_;
  double clock_ = 0, seconds_ = 0; // (its clock, and its last step)
  RealClock::time_point stepped_;
  std::optional<ScratchPadd::Scene::Vector3> picked_;
  ScratchPadd::Scene::Vector3 heldAt_{};
  double heldUntil_ = -1;
};

} // namespace CosmicHex::Handheld
