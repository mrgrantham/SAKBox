// CameraRig.hpp - the board's show camera: laid over the game's own camera,
// it comes close to what a show points at (a ship flying, a ship you've
// picked to move) and goes back to the game's own, always easing there and
// never faster than its speed limits. It's one heavy thing on a spring (a
// critically damped follower on where it looks, how close it is and how
// low it looks), so it starts and stops slowly, carries its speed through
// a change of aim and never overshoots (Lasseter, "Principles of
// Traditional Animation Applied to 3D Computer Animation", 2.2 Timing: "A
// heavy body is slower to accelerate and decelerate than a light one";
// 2.7 Slow in and out; 2.5 Overlapping action: never brought to a stop
// before the next action). Shared by every platform: the DS, the 3DS and a
// desktop see the same moves, at the same speeds.
//
//   CameraRig rig;
//   rig.aim(CameraRig::Close{.at = ship, .tilt = kCloseUpTilt}); // (std::nullopt: back)
//   rig.step(seconds, game);          // each drawn frame, the game's camera now
//   camera = rig.over(game);          // the game's, as the rig has it now
//   rig.secondsToFrame(point, tilt)   // about how long it needs to get there
#pragma once

#include <ScratchPadd/Scene/Types.hpp>

#include <optional>

namespace CosmicHex::Handheld {

// How much lower the close-up looks at the board than the game's camera
// (degrees): lower, a flight reads as a flight over a landscape (Schell,
// The Art of Game Design 2nd ed. ch. 29, p. 465: a lower camera makes
// motion feel faster; the user's: "I love the low angle"). How low each
// screen can go is set by its near plane. Twice as close, the lower it
// looks the nearer the eye the screen's foot meets the board, and on a
// console the board's near plane is 3 units (kBoardNearPlane, as far out
// as the DS's coarse depth buffer needs): anything nearer is cut away. So
// each console looks as low as keeps the tallest piece (a colony's top)
// at the screen's foot past it (CameraRig_test).
//   A DS's 4:3 screen sees more above and below than the 3DS's 5:3 the
// cameras are made for, so its foot meets the board sooner: 13 degrees
// (14 would cut a colony's top). The 3DS: 20 (21 would). A desktop's rig
// draws as near as a player's own look does (ViewControl's near plane:
// its depth buffer is fine), so it goes as low as looked best on the Mac.
inline constexpr float kDsCloseUpTiltDegrees = 13;
inline constexpr float kThreeDsCloseUpTiltDegrees = 20;
inline constexpr float kDesktopCloseUpTiltDegrees = 22;
#if defined(__NDS__)
inline constexpr float kCloseUpTiltDegrees = kDsCloseUpTiltDegrees;
#elif defined(__3DS__)
inline constexpr float kCloseUpTiltDegrees = kThreeDsCloseUpTiltDegrees;
#else
inline constexpr float kCloseUpTiltDegrees = kDesktopCloseUpTiltDegrees;
#endif
inline constexpr float kRadiansADegree = 3.14159265f / 180;
inline constexpr float kCloseUpTilt = kCloseUpTiltDegrees * kRadiansADegree;

class CameraRig {
public:
  // How close it comes: twice as close as the game's camera, the point it
  // comes to in the middle of the screen
  static constexpr float kZoom = 2;
  // Its speed limits: how fast where it looks may slide (board units a
  // second: a hex is about 1.7), how fast it may zoom (the log of its
  // nearness a second: from the whole board to twice as close in no less
  // than 0.77 s) and how fast it may lower or raise its eye (radians a
  // second). The close-up's first camera reached 25 units and 3.3 a
  // second, a jolt; these are a quarter of that
  static constexpr float kMostPan = 6, kMostZoom = 0.9f, kMostTilt = 0.6f;
  // How stiffly it follows its aim (the spring's angular frequency, a
  // second's radians: it settles in about a second)
  static constexpr float kStiffness = 3.6f;
  // The lowest it ever looks, whatever the game's camera (degrees above
  // the board: a desktop player's own look may already be low)
  static constexpr float kLowestElevation = 10 * kRadiansADegree;

  // Where it's aimed: a point on the board, come twice as close to, and
  // how much lower to look (radians)
  struct Close {
    ScratchPadd::Scene::Vector3 at;
    float tilt = 0;
  };
  // Aimed close at a point, or (nothing) back to the game's own camera
  void aim(std::optional<Close> close) { aim_ = close; }
  // Moved on by `seconds`, toward its aim or the game's camera `game` (a
  // long frame counts as at most kLongestStep: it never jumps)
  void step(double seconds, const ScratchPadd::Scene::Camera &game);
  // `game` as the rig has it now: exactly the game's own when it's back
  ScratchPadd::Scene::Camera over(const ScratchPadd::Scene::Camera &game) const;
  // Back at the game's own camera at once (a new game, Animations Off)
  void rest() { *this = CameraRig{}; }

  // Whether it's anywhere but the game's own camera (still moving, or held
  // close): the screen is drawn again while it is
  bool away() const { return away_; }
  // About how long it needs to come close to `at` at `tilt` from where it
  // is now (the slowest of its three ways, each at its speed limit)
  double secondsToFrame(ScratchPadd::Scene::Vector3 at, float tilt) const;
  // Where it is now: how many times closer than the game's camera, how
  // much lower it looks (radians), and the point it looks at
  float nearness() const;
  float tilt() const { return tilt_.value; }
  ScratchPadd::Scene::Vector3 lookingAt() const {
    return away_ ? ScratchPadd::Scene::Vector3{lookX_.value, 0, lookZ_.value}
                 : ScratchPadd::Scene::Vector3{homeX_, 0, homeZ_};
  }

  static constexpr double kLongestStep = 0.1;

private:
  // One of its ways of moving: where it is and how fast it's going
  struct Channel {
    float value = 0, speed = 0;
  };
  // Each channel's spring pull toward `goal` over `seconds`
  static void pull(Channel &channel, float goal, float seconds);
  bool settledAtHome() const;

  std::optional<Close> aim_;
  bool away_ = false;
  // (where it looks, on the board; how close: the log of its nearness,
  // 0 the game's own; how much lower than the game's camera it looks)
  Channel lookX_, lookZ_, logNearness_, tilt_;
  // The game's camera's point on the board, as last stepped: where it goes
  // back to
  float homeX_ = 0, homeZ_ = 0;
};

} // namespace CosmicHex::Handheld
