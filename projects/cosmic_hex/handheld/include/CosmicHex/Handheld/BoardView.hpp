// BoardView.hpp - the cameras the top screen sees the board with: the game's,
// from above and in front and turned by L and R, and the setup's, from
// straight above, with the board coming down from one to the other as a game
// starts (the user's).
//
//   renderer.beginFrame(cameraBetween(topDownCamera(), gameCamera(turn), down), ...);
//
// Their near plane is as far out as the dice allow: a perspective camera's
// depth buffer is finest near that plane, and the DS's is coarse, so the
// board's thin layers (the chips, the chosen hex's ring: BoardPieces.hpp)
// need it there to stay in front of the tiles under them.
#pragma once

#include <CosmicHex/Handheld/DesignScale.hpp>

#include <ScratchPadd/Motion/Motion.hpp>
#include <ScratchPadd/Scene/Types.hpp>

#include <algorithm>
#include <cmath>
#include <optional>

namespace CosmicHex::Handheld {

// The cameras' near plane: the dice roll on a glass 6 in front of the
// camera (DicePieces.hpp's glassFrame), well beyond it, and the board is
// nearer than 9 nowhere; the far plane is past the stars under the board
inline constexpr float kBoardNearPlane = 3;
inline constexpr float kBoardFarPlane = 60;

// The game's camera: from above and in front, turned `turn` radians about
// the board (looking a little in front of the centre, so the near hexes stay
// on the screen)
inline ScratchPadd::Scene::Camera gameCamera(float turn) {
  const float distance = 9.5f, height = 9.5f;
  return {.eye = {distance * std::sin(turn), height, distance * std::cos(turn)},
          .target = {1.2f * std::sin(turn), 0, 1.2f * std::cos(turn)},
          .up = {0, 1, 0},
          .fieldOfView = 50,
          .nearPlane = kBoardNearPlane,
          .farPlane = kBoardFarPlane};
}

// The board from straight above, all of it on the screen (the setup's view,
// like the flat map; up the screen is away from the game's camera)
inline ScratchPadd::Scene::Camera topDownCamera() {
  return {.eye = {0, 18, 0.01f},
          .target = {0, 0, 0},
          .up = {0, 0, -1},
          .fieldOfView = 50,
          .nearPlane = kBoardNearPlane,
          .farPlane = kBoardFarPlane};
}

// The game's camera following the corner you choose (the user's choice:
// follow only, no zoom): the board slides so the corner comes to the
// middle, over half a second, slow in and out, and back when nothing's
// chosen. It slides no further than kFurthest from the board's own
// centre, so the board never leaves the screen for an edge corner.
//
//   follow.aim(cornerPoint, now);     // (nothing: back to the middle)
//   camera = follow.camera(turn, now);
class CameraFollow {
public:
  static constexpr float kSeconds = 0.5f, kFurthest = 3.5f;
  void aim(std::optional<ScratchPadd::Scene::Vector3> point, double now) {
    const ScratchPadd::Scene::Vector3 to = point ? clamped(*point) : ScratchPadd::Scene::Vector3{};
    if ((to - to_).length() < 1e-4f)
      return;
    from_ = offsetAt(now); // (from wherever it's got to)
    to_ = to;
    since_ = now;
  }
  ScratchPadd::Scene::Vector3 offsetAt(double now) const {
    const auto t = static_cast<float>(std::clamp((now - since_) / kSeconds, 0.0, 1.0));
    return from_ +
           (to_ - from_) * ScratchPadd::Motion::along(ScratchPadd::Motion::Curve::Gentle, t);
  }
  ScratchPadd::Scene::Camera camera(float turn, double now) const {
    ScratchPadd::Scene::Camera c = gameCamera(turn);
    const ScratchPadd::Scene::Vector3 offset = offsetAt(now);
    c.eye = c.eye + offset;
    c.target = c.target + offset;
    return c;
  }
  bool moving(double now) const { return now - since_ < kSeconds; }

private:
  static ScratchPadd::Scene::Vector3 clamped(ScratchPadd::Scene::Vector3 p) {
    p.y = 0; // (along the board)
    const float length = p.length();
    return length > kFurthest ? p * (kFurthest / length) : p;
  }
  ScratchPadd::Scene::Vector3 from_{}, to_{};
  double since_ = -1e9;
};

// A desktop's own look at the board (the owner's): the wheel zooms from the
// whole board down to about three hexes, toward what's under the pointer;
// a drag orbits it, up to kMostTurn either way of the game's turn and
// kLeastTilt to kMostTilt degrees above the board, about a pivot that stays
// on the board (Fitzmaurice et al., Safe 3D Navigation: the pivot on the
// model, limits, and a way back); Home puts it back as the game has it.
// Once it's moved, the game's following the chosen corner waits until Home
// (the app's: CameraFollow::aim only while !moved()).
//
//   view.zoom(game, notches, pointUnderTheMouse);
//   view.orbit(game, degreesAcross, degreesDown);
//   camera = view.apply(game);
class ViewControl {
public:
  static constexpr float kNearest = 4.5f, kFarthest = 17;                 // (from the pivot)
  static constexpr float kMostTurn = 25, kLeastTilt = 35, kMostTilt = 70; // (degrees)
  static constexpr float kMostPan = 4.5f; // (the pivot from the board's middle)
  static constexpr float kNotch = 0.85f;  // (each notch in: the distance times this)
  // The near plane of a look that's been moved: the closest look's nearest
  // tiles and pieces are well past it, with room before them for the shows,
  // drawn as many times nearer as it is (TopViews' nearness)
  static constexpr float kNearPlane = 0.4f;

  bool moved() const { return distance_ > 0 || turn_ != 0 || tilt_ > 0 || panned_; }
  void home() { *this = ViewControl{}; }

  // `notches` of the wheel (up and away: closer), toward `towards` on the
  // board (the pivot moves as far toward it as the distance shrinks)
  void zoom(const ScratchPadd::Scene::Camera &game, float notches,
            std::optional<ScratchPadd::Scene::Vector3> towards = std::nullopt) {
    const Look look = lookOf(game);
    const float wanted = std::clamp(look.distance * std::pow(kNotch, notches), kNearest, kFarthest);
    if (towards && look.distance > 0) {
      const ScratchPadd::Scene::Vector3 pivot = game.target + pan_;
      setPivot(game, pivot + (ScratchPadd::Scene::Vector3{towards->x, 0, towards->z} - pivot) *
                                 (1 - wanted / look.distance));
    }
    distance_ = wanted;
  }
  // Turned `across` degrees about the board's up, and tilted `down` more
  // toward looking straight down
  void orbit(const ScratchPadd::Scene::Camera &game, float across, float down) {
    const Look look = lookOf(game);
    turn_ = std::clamp(turn_ + across, -kMostTurn, kMostTurn);
    tilt_ = std::clamp(look.tilt + down, kLeastTilt, kMostTilt);
  }
  // The game's camera as the player has moved it
  ScratchPadd::Scene::Camera apply(const ScratchPadd::Scene::Camera &game) const {
    if (!moved())
      return game;
    const Look look = lookOf(game);
    constexpr float kRadians = kPi / 180;
    const float yaw = look.yaw + turn_ * kRadians, tilt = look.tilt * kRadians;
    ScratchPadd::Scene::Camera camera = game;
    camera.target = game.target + pan_;
    camera.eye =
        camera.target + ScratchPadd::Scene::Vector3{std::sin(yaw) * std::cos(tilt), std::sin(tilt),
                                                    std::cos(yaw) * std::cos(tilt)} *
                            look.distance;
    camera.up = {0, 1, 0};
    camera.nearPlane = kNearPlane;
    return camera;
  }

private:
  // Where a camera looks from: how far, how high (degrees) and which way
  // round (radians), the player's own where they've moved it
  struct Look {
    float distance, tilt, yaw;
  };
  Look lookOf(const ScratchPadd::Scene::Camera &game) const {
    const ScratchPadd::Scene::Vector3 back = game.eye - game.target;
    const auto length = static_cast<float>(back.length());
    constexpr float kDegrees = 180 / kPi;
    const float gameTilt =
        length > 0 ? std::asin(static_cast<float>(back.y) / length) * kDegrees : kMostTilt;
    return {distance_ > 0 ? distance_ : length, tilt_ > 0 ? tilt_ : gameTilt,
            std::atan2(static_cast<float>(back.x), static_cast<float>(back.z))};
  }
  // The pivot put at `pivot` on the board, no further than kMostPan from
  // its middle
  void setPivot(const ScratchPadd::Scene::Camera &game, ScratchPadd::Scene::Vector3 pivot) {
    pivot.y = 0;
    const auto length = static_cast<float>(pivot.length());
    if (length > kMostPan)
      pivot = pivot * (kMostPan / length);
    pan_ = pivot - ScratchPadd::Scene::Vector3{game.target.x, 0, game.target.z};
    panned_ = true;
  }

  float distance_ = 0, turn_ = 0, tilt_ = 0; // (0: the game's own)
  ScratchPadd::Scene::Vector3 pan_{};
  bool panned_ = false;
};

// The shape the cameras are made for: a 3DS's top screen, 5:3 (the DS's
// 4:3 sees the board as high and a little less of it at the sides)
inline constexpr float kDesignAspect = 400.0f / 240;

// `camera` fitted to a view `aspect` times as wide as it's high: in one
// narrower than `designAspect`, its field of view widened so as much
// shows across as it was made to (a desktop window's board, beside its
// dock); as it is otherwise, as a wider view shows more at the sides
inline ScratchPadd::Scene::Camera fittedTo(ScratchPadd::Scene::Camera camera, float aspect,
                                           float designAspect = kDesignAspect) {
  if (aspect <= 0 || aspect >= designAspect)
    return camera;
  constexpr float kDegrees = 180 / kPi;
  const float half = static_cast<float>(camera.fieldOfView) / 2 / kDegrees;
  camera.fieldOfView = 2 * std::atan(std::tan(half) * designAspect / aspect) * kDegrees;
  return camera;
}

// The shape a stage `width` by `height` fits its cameras as (fittedTo): a
// desktop window's board its own (beside the dock it's often narrower than a
// 3DS's, and widening the view keeps the board's sides in), but a console's
// screen always the shape the cameras were made for. A DS's 4:3 is narrower
// than that too, and fitted as its own its view was widened by a quarter, so
// the whole board was drawn at 0.8 of its size, every tile with a third
// fewer pixels on a screen with none to spare; as made for, its board is as
// big on the screen as on a 3DS, the homes just inside its sides
inline float fittedAspect(float width, float height, bool desktop) {
  return desktop ? width / std::max(1.0f, height) : kDesignAspect;
}

// `t` of the way from one camera to another (0 to 1)
inline ScratchPadd::Scene::Camera cameraBetween(const ScratchPadd::Scene::Camera &from,
                                                const ScratchPadd::Scene::Camera &to, float t) {
  ScratchPadd::Scene::Camera out = to;
  out.eye = from.eye + (to.eye - from.eye) * t;
  out.target = from.target + (to.target - from.target) * t;
  out.up = (from.up + (to.up - from.up) * t).normalised();
  return out;
}

} // namespace CosmicHex::Handheld
