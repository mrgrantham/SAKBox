#include <CosmicHex/Handheld/ShowCamera.hpp>

#include <algorithm>
#include <chrono>

namespace CosmicHex::Handheld {

bool ShowCamera::advance(RealClock::time_point now, double rate, bool off) {
  seconds_ =
      std::min(std::chrono::duration<double>(now - stepped_).count(), CameraRig::kLongestStep) *
      rate;
  stepped_ = now;
  if (off) {
    rig_.rest(); // (no shows: the camera stays the game's)
    return false;
  }
  clock_ += seconds_;
  return true;
}

ScratchPadd::Scene::Camera ShowCamera::over(const ScratchPadd::Scene::Camera &game,
                                            const std::optional<Flying> &flying) {
  rig_.aim(aim(flying));
  rig_.step(seconds_, game);
  return rig_.over(game);
}

// Where it's aimed now: the ship flying, low over the board, and there for
// kSecondsHeldClose after it lands; else the ship you've picked; else
// nothing, the game's own camera
std::optional<CameraRig::Close> ShowCamera::aim(const std::optional<Flying> &flying) {
  if (flying) {
    heldAt_ = flying->at;
    if (flying->landing)
      heldUntil_ = clock_ + kSecondsHeldClose; // (counted from its landing)
    return CameraRig::Close{.at = heldAt_, .tilt = kCloseUpTilt};
  }
  if (picked_)
    return CameraRig::Close{.at = *picked_, .tilt = 0};
  if (clock_ < heldUntil_)
    return CameraRig::Close{.at = heldAt_, .tilt = kCloseUpTilt};
  return std::nullopt;
}

} // namespace CosmicHex::Handheld
