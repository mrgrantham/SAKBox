#include <ScratchPadd/Effects/ShadowBlob.hpp>

#include <ScratchPadd/Scene/Primitives.hpp>

#include <gtest/gtest.h>

#include <cstdio>

using namespace ScratchPadd::Effects;
namespace Scene = ScratchPadd::Scene;

namespace {
// How far across a shadow is (the disc is 1 across its radius, along x)
float radiusOf(const Blob &blob) { return blob.where.applyToDirection({1, 0, 0}).length(); }
} // namespace

TEST(ShadowBlob, LiesRightUnderWhatCastsIt) {
  const auto blob = shadowUnder({3, 0.5f, -2}, 0, 0.3f);
  ASSERT_TRUE(blob);
  const Scene::Vector3 middle = blob->where.position();
  EXPECT_FLOAT_EQ(middle.x, 3);
  EXPECT_FLOAT_EQ(middle.z, -2);
  EXPECT_NEAR(middle.y, BlobLook{}.lift, 1e-6f); // (a hair above the table)
}

TEST(ShadowBlob, LiesFlatFacingUp) {
  const auto blob = shadowUnder({0, 0, 0}, 0, 1);
  ASSERT_TRUE(blob);
  const Scene::Vector3 up = blob->where.applyToDirection({0, 0, 1}).normalised();
  EXPECT_NEAR(up.y, 1, 1e-6f);
  // (its edge stays on the table)
  EXPECT_NEAR(blob->where.apply({0, 1, 0}).y, blob->where.position().y, 1e-6f);
}

TEST(ShadowBlob, OnTheTableItIsItsSizeAndDarkest) {
  const BlobLook look;
  const auto blob = shadowUnder({0, 0, 0}, 0, 0.4f, look);
  ASSERT_TRUE(blob);
  EXPECT_NEAR(radiusOf(*blob), 0.4f, 1e-6f);
  EXPECT_EQ(blob->alpha, look.darkest);
}

TEST(ShadowBlob, HigherIsWiderAndFainter) {
  const auto low = shadowUnder({0, 0.2f, 0}, 0, 0.3f);
  const auto high = shadowUnder({0, 1.5f, 0}, 0, 0.3f);
  ASSERT_TRUE(low && high);
  EXPECT_GT(radiusOf(*high), radiusOf(*low));
  EXPECT_LT(high->alpha, low->alpha);
}

TEST(ShadowBlob, GoneOnceHighEnough) {
  const BlobLook look{.fadesBy = 2};
  EXPECT_TRUE(shadowUnder({0, 1.8f, 0}, 0, 0.3f, look));
  EXPECT_FALSE(shadowUnder({0, 2.0f, 0}, 0, 0.3f, look));
  EXPECT_FALSE(shadowUnder({0, 5, 0}, 0, 0.3f, look));
}

TEST(ShadowBlob, OnARaisedTable) {
  const auto blob = shadowUnder({1, 1.25f, 1}, 1, 0.3f);
  ASSERT_TRUE(blob);
  EXPECT_NEAR(blob->where.position().y, 1 + BlobLook{}.lift, 1e-6f);
  // (something sunk into the table stands on it: its darkest)
  const auto sunk = shadowUnder({1, 0.5f, 1}, 1, 0.3f);
  ASSERT_TRUE(sunk);
  EXPECT_EQ(sunk->alpha, BlobLook{}.darkest);
}

TEST(ShadowBlob, TheDiscIsSoftSolidInTheMiddleClearAtItsRim) {
  const SoftDisc disc(12);
  const Scene::MeshData mesh = disc.data();
  EXPECT_EQ(disc.triangles(), 36u); // (a fan and a band of quads)
  EXPECT_EQ(mesh.vertices.front().colour.a, 255);
  for (const Scene::Vertex &vertex : mesh.vertices) {
    const float out = Scene::Vector3{vertex.position.x, vertex.position.y, 0}.length();
    if (out > 0.99f) {
      EXPECT_EQ(vertex.colour.a, 0);
    }
  }
  EXPECT_TRUE(Scene::hasTranslucentVertices(mesh)); // (drawn after the solid things)
}

TEST(ShadowBlob, WhatTheDiscCostsADs) {
  // (as the DS would count it, were it drawn there: its polygons and their
  // vertices, of a frame's 2048 and 6144)
  for (const int segments : {8, 12, 16}) {
    const SoftDisc disc(segments);
    const Scene::FrameCounts cost = Scene::costOf(disc.data());
    std::printf("soft disc, %d segments: %u polygons, %u vertices, %zu bytes of vertices\n",
                segments, cost.polygons, cost.vertices, disc.data().vertices.size_bytes());
    EXPECT_LE(cost.polygons, static_cast<unsigned>(3 * segments));
  }
}

TEST(ShadowBlob, AMoteFacesTheCamera) {
  const Scene::Camera camera{.eye = {0, 5, 5}, .target = {0, 0, 0}};
  const Scene::Transform where = facing(camera, {1, 0, 0}, 0.2f);
  const Scene::Vector3 toEye = (camera.eye - where.position()).normalised();
  const Scene::Vector3 front = where.applyToDirection({0, 0, 1}).normalised();
  const Scene::Vector3 forward = (camera.target - camera.eye).normalised();
  EXPECT_NEAR(front.dot(forward * -1), 1, 1e-5f);
  EXPECT_GT(front.dot(toEye), 0.9f);
  EXPECT_NEAR(where.applyToDirection({1, 0, 0}).length(), 0.2f, 1e-6f);
}
