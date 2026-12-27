// A camera's view as every desktop backend works it out (View.hpp), and the
// scene's types as GLM's (Glm.hpp). No window
#include <ScratchPadd/Scene/Desktop/View.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cmath>

using namespace ScratchPadd::Scene;

namespace {

// 5 from the origin, looking at it: at 90 degrees it sees 5 up and down there
const Camera kCamera{.eye = {0, 0, 5}, .fieldOfView = 90, .nearPlane = 1, .farPlane = 9};

struct Place {
  bool seen = false;
  float x = -1, y = -1;
};
Place placeOf(const View &view, const Vector3 &point, int points, int pixels) {
  Place place;
  place.seen = view.toScreen(point, points, pixels, place.x, place.y);
  return place;
}

} // namespace

TEST(ViewTest, APointIsWhereTheCameraSeesIt) {
  // 200 x 100 pixels: twice as wide as it's tall, so it sees 10 to each side
  const View view(kCamera, {0, 0, 200, 100}, DepthRange::ZeroToOne);
  struct Case {
    Vector3 point;
    float x, y;
  };
  for (const Case &c : std::array<Case, 4>{{{{0, 0, 0}, 100, 50},
                                            {{10, 5, 0}, 200, 0},
                                            {{-10, -5, 0}, 0, 100},
                                            {{0, 2.5f, 0}, 100, 25}}}) {
    const Place place = placeOf(view, c.point, 200, 200);
    EXPECT_TRUE(place.seen);
    EXPECT_NEAR(place.x, c.x, 1e-3f);
    EXPECT_NEAR(place.y, c.y, 1e-3f);
  }
}

// (a Retina screen has two pixels a point)
TEST(ViewTest, APartOfTheScreenHasItsPointsThereInPoints) {
  const View view(kCamera, {400, 200, 400, 200}, DepthRange::ZeroToOne);
  const Place place = placeOf(view, {0, 0, 0}, 400, 800);
  EXPECT_TRUE(place.seen);
  EXPECT_NEAR(place.x, 300, 1e-3f);
  EXPECT_NEAR(place.y, 150, 1e-3f);
}

TEST(ViewTest, APointBehindTheCameraIsNowhere) {
  const View view(kCamera, {0, 0, 200, 100}, DepthRange::ZeroToOne);
  const Place place = placeOf(view, {0, 0, 6}, 200, 200);
  EXPECT_FALSE(place.seen);
  EXPECT_EQ(place.x, -1); // (left as they were)
  EXPECT_EQ(place.y, -1);
}

TEST(ViewTest, DepthGoesFromTheNearPlaneToTheFarOneInTheRangeAskedFor) {
  const auto depthAt = [](DepthRange depths, float z) {
    const View view(kCamera, {0, 0, 200, 100}, depths);
    const glm::vec4 clip = view.viewProj * glm::vec4(0, 0, z, 1);
    return clip.z / clip.w;
  };
  // (the near plane is at z = 4, the far one at -4)
  EXPECT_NEAR(depthAt(DepthRange::ZeroToOne, 4), 0, 1e-5f);
  EXPECT_NEAR(depthAt(DepthRange::ZeroToOne, -4), 1, 1e-5f);
  EXPECT_NEAR(depthAt(DepthRange::MinusOneToOne, 4), -1, 1e-5f);
  EXPECT_NEAR(depthAt(DepthRange::MinusOneToOne, -4), 1, 1e-5f);
}

TEST(ViewTest, WhatsOutOfSightFollowsTheRectsShape) {
  const Bounds small{{}, 0.5f};
  const Transform toTheSide = Transform::translation({8, 0, 0});
  EXPECT_FALSE(
      View(kCamera, {0, 0, 200, 100}, DepthRange::ZeroToOne).frustum->outside(small, toTheSide));
  EXPECT_TRUE(
      View(kCamera, {0, 0, 100, 100}, DepthRange::ZeroToOne).frustum->outside(small, toTheSide));
}

// A window minimised, or a view too thin for a pixel
TEST(ViewTest, ARectWithNoHeightHasNumbersStill) {
  const View view(kCamera, {0, 0, 200, 0}, DepthRange::MinusOneToOne);
  for (int column = 0; column < 4; ++column)
    for (int row = 0; row < 4; ++row)
      EXPECT_TRUE(std::isfinite(view.viewProj[column][row]));
}

TEST(ViewTest, BeforeAFrameNothingIsOutOfSight) {
  const View view;
  EXPECT_FALSE(view.frustum.has_value());
}

TEST(GlmTest, ATransformMovesAPointTheSame) {
  const Transform where = Transform::translation({1, 2, 3}) * Transform::rotation({0, 1, 0}, 0.7f) *
                          Transform::scaling({2, 3, 4});
  const Vector3 point{0.5f, -1, 2};
  const glm::vec4 moved = toGlm(where) * glm::vec4(toGlm(point), 1.0f);
  const Vector3 expected = where.apply(point);
  EXPECT_NEAR(moved.x, expected.x, 1e-5f);
  EXPECT_NEAR(moved.y, expected.y, 1e-5f);
  EXPECT_NEAR(moved.z, expected.z, 1e-5f);
  EXPECT_FLOAT_EQ(moved.w, 1);
}

TEST(GlmTest, AColourGoesFromNoughtToOne) {
  EXPECT_EQ(toGlm(Colour{255, 0, 51}), glm::vec3(1, 0, 0.2f));
}
