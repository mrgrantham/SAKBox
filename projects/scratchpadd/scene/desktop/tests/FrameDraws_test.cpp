// Where a frame's draws go on every desktop backend, and what they count as
// (FrameDraws.hpp). No window
#include <ScratchPadd/Scene/Desktop/FrameDraws.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <vector>

using namespace ScratchPadd::Scene;

namespace {

// From 5 along z, looking at the origin
const View kView({.eye = {0, 0, 5}}, {0, 0, 100, 100}, DepthRange::ZeroToOne);
const MeshFacts kSolid{.cost = {.polygons = 6, .vertices = 24}, .bounds = {{}, 1}};
const Material kPlain{};
const Material kGlass{.alpha = 12};

std::vector<std::uint32_t> meshesOf(const std::vector<FrameDraws::Later> &later) {
  std::vector<std::uint32_t> ids;
  ids.reserve(later.size());
  for (const FrameDraws::Later &item : later)
    ids.push_back(item.mesh.id);
  return ids;
}

} // namespace

TEST(FrameDrawsTest, ASolidMeshInSightIsForNow) {
  FrameDraws draws;
  EXPECT_TRUE(draws.isForNow(kView, Mesh{1}, kSolid, {}, kPlain));
  EXPECT_TRUE(draws.later.empty());
  EXPECT_EQ(draws.counts, FrameCounts{}); // (counted once it's sent)
}

TEST(FrameDrawsTest, OneOutOfSightIsCountedAndNoMore) {
  FrameDraws draws;
  const Transform behind = Transform::translation({0, 0, 8});
  EXPECT_FALSE(draws.isForNow(kView, Mesh{1}, kSolid, behind, kPlain));
  EXPECT_FALSE(draws.isForNow(kView, Mesh{1}, kSolid, behind, kGlass));
  EXPECT_TRUE(draws.later.empty());
  EXPECT_EQ(draws.counts, FrameCounts{.culled = 2});
}

// (as a backend asked to draw before its first frame)
TEST(FrameDrawsTest, WithNoViewYetNothingIsOutOfSight) {
  FrameDraws draws;
  EXPECT_TRUE(draws.isForNow(View{}, Mesh{1}, kSolid, Transform::translation({0, 0, 8}), kPlain));
}

TEST(FrameDrawsTest, SeeThroughOnesAreKeptByMaterialOrByMesh) {
  FrameDraws draws;
  MeshFacts tinted = kSolid;
  tinted.translucent = true;
  const Transform where = Transform::translation({0, 0, 2});
  EXPECT_FALSE(draws.isForNow(kView, Mesh{1}, kSolid, where, kGlass));
  EXPECT_FALSE(draws.isForNow(kView, Mesh{2}, tinted, where, kPlain));
  ASSERT_EQ(meshesOf(draws.later), (std::vector<std::uint32_t>{1, 2}));
  EXPECT_EQ(draws.later[0].material.alpha, 12);
  EXPECT_EQ(draws.later[0].where.position(), where.position());
  EXPECT_FLOAT_EQ(draws.later[0].distance, 3);
  EXPECT_EQ(draws.counts, FrameCounts{});
}

TEST(FrameDrawsTest, KeptOnesGoFarthestFirst) {
  FrameDraws draws;
  // (3 and 4 are as far as each other: they stay as they were drawn)
  std::uint32_t id = 0;
  for (const float z : std::array<float, 5>{3, -4, 0, 0, 2})
    draws.isForNow(kView, Mesh{++id}, kSolid, Transform::translation({0, 0, z}), kGlass);
  draws.sortLater();
  EXPECT_EQ(meshesOf(draws.later), (std::vector<std::uint32_t>{2, 3, 4, 5, 1}));
}

TEST(FrameDrawsTest, WhatsSentIsCountedAsTheDsWould) {
  FrameDraws draws;
  draws.count(kSolid);
  draws.count(kSolid);
  EXPECT_EQ(draws.counts, (FrameCounts{.polygons = 12, .vertices = 48, .draws = 2}));
  const std::vector<Vertex> lines(6);
  draws.countLines(lines);
  EXPECT_EQ(draws.counts, (FrameCounts{.polygons = 15, .vertices = 57, .draws = 3}));
}

TEST(FrameDrawsTest, AFrameBeginsWithNothingDrawn) {
  FrameDraws draws;
  draws.count(kSolid);
  draws.isForNow(kView, Mesh{1}, kSolid, {}, kGlass);
  draws.beginFrame();
  EXPECT_EQ(draws.counts, FrameCounts{});
  EXPECT_TRUE(draws.later.empty());
}

TEST(LineVerticesTest, TwoEndsMakeALineAndOneLeftOverNone) {
  const std::array<Vector3, 5> ends{{{1, 0, 0}, {2, 0, 0}, {3, 0, 0}, {4, 0, 0}, {5, 0, 0}}};
  const std::vector<Vertex> vertices = lineVertices(ends);
  ASSERT_EQ(vertices.size(), 4u);
  for (std::size_t i = 0; i < vertices.size(); ++i) {
    EXPECT_EQ(vertices[i].position, ends[i]);
    EXPECT_EQ(vertices[i].colour, Colour{}); // (white: the draw's colour multiplies it)
  }
  EXPECT_TRUE(lineVertices({}).empty());
}
