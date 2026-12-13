// ShadowBlob.hpp - soft round shadows under what stands or flies over a
// table: a dark disc on the table under each thing, fading to nothing at
// its edge, wider and fainter the higher the thing is (a blob shadow, the
// cheapest of contact shadows: Gregory, Game Engine Architecture 4th ed.
// vol. 2, 12.5, contact shadows; no shadow map, one small mesh drawn once
// a thing). The disc is a mesh made once (softDisc); each frame,
// shadowUnder says where it lies and how dark. The same disc, turned to
// face the camera (facing), draws a mote of dust (Puffs.hpp).
//
//   const SoftDisc disc(16);  Mesh blob = renderer.load(disc.data());
//   if (const auto shadow = shadowUnder(ship, 0, 0.3f))
//     renderer.draw(blob, shadow->where, {.shading = Unlit, .colour = {0, 0, 0},
//                                         .alpha = shadow->alpha});
#pragma once

#include <ScratchPadd/Scene/MeshData.hpp>
#include <ScratchPadd/Scene/Types.hpp>

#include <cstdint>
#include <optional>
#include <vector>

namespace ScratchPadd::Effects {

namespace Scene = ScratchPadd::Scene;

// A disc of radius 1 in the x-y plane, facing +z: white, solid in the
// middle and clear at its rim, with a ring between (a soft fall-off, the
// GPU blending between its vertices' alphas: drawn translucent). A fan of
// `segments` round the middle and a band of as many quads out to the rim.
// Unlit, its colour and opacity are the material's
class SoftDisc {
public:
  explicit SoftDisc(int segments = 16);
  Scene::MeshData data() const { return {vertices_, indices_, {}, true}; }
  std::size_t triangles() const { return indices_.size() / 3; }

  // How solid the ring between is, and where (a share of the radius)
  static constexpr std::uint8_t kRingAlpha = 150;
  static constexpr float kRing = 0.5f;

private:
  std::vector<Scene::Vertex> vertices_;
  std::vector<std::uint32_t> indices_;
};

// How a shadow looks: how dark at its darkest (a material's alpha, 0-31),
// how high its thing can be before it's gone, how much wider it grows on
// the way (a share of its radius a unit of height), and how far above the
// table it lies (enough to stay in front of it in the depth buffer)
struct BlobLook {
  std::uint8_t darkest = 14;
  float fadesBy = 2.5f;
  float widens = 0.4f;
  float lift = 0.02f;
};

// Where a shadow lies and how dark it is
struct Blob {
  Scene::Transform where; // (the disc's: lying on the table, scaled to its radius)
  std::uint8_t alpha = 0; // (0-31)
};

// The shadow of something at `at` (its foot, the bottom of it) over a table
// at height `table`, `radius` across where it stands on the table: right
// under it (light from overhead, so the shadow says where it is above the
// table), wider and fainter the higher it is; none once it's `fadesBy` up.
// Something below the table's top stands on it
std::optional<Blob> shadowUnder(const Scene::Vector3 &at, float table, float radius,
                                const BlobLook &look = {});

// The disc lying on the table (facing up), at `centre`, `radius` across
Scene::Transform lyingAt(const Scene::Vector3 &centre, float radius);
// ...and standing up to face `camera` (a billboard), at `centre`
Scene::Transform facing(const Scene::Camera &camera, const Scene::Vector3 &centre, float radius);

} // namespace ScratchPadd::Effects
