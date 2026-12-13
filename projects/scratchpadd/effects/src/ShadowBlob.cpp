// ShadowBlob.cpp - the soft disc and where a shadow lies (ShadowBlob.hpp)
#include <ScratchPadd/Effects/ShadowBlob.hpp>

#include <algorithm>
#include <cmath>

namespace ScratchPadd::Effects {

SoftDisc::SoftDisc(int segments) {
  segments = std::max(3, segments);
  const Scene::Vector3 normal{Scene::Scalar(0), Scene::Scalar(0), Scene::Scalar(1)};
  const auto vertex = [&](float x, float y, std::uint8_t alpha) {
    vertices_.push_back({.position = {Scene::Scalar(x), Scene::Scalar(y), Scene::Scalar(0)},
                         .normal = normal,
                         .colour = {255, 255, 255, alpha}});
  };
  vertex(0, 0, 255); // (0: the middle; then each segment's ring and rim)
  constexpr float kWholeTurn = 6.2831853f;
  for (int i = 0; i < segments; ++i) {
    const float angle = kWholeTurn * static_cast<float>(i) / static_cast<float>(segments);
    const float c = std::cos(angle), s = std::sin(angle);
    vertex(kRing * c, kRing * s, kRingAlpha);
    vertex(c, s, 0);
  }
  const auto ring = [](int i) { return static_cast<std::uint32_t>(1 + 2 * i); };
  const auto rim = [](int i) { return static_cast<std::uint32_t>(2 + 2 * i); };
  for (int i = 0; i < segments; ++i) {
    const int next = (i + 1) % segments;
    // (counter-clockwise seen from +z)
    indices_.insert(indices_.end(), {0, ring(i), ring(next)});
    indices_.insert(indices_.end(), {ring(i), rim(i), rim(next)});
    indices_.insert(indices_.end(), {ring(i), rim(next), ring(next)});
  }
}

std::optional<Blob> shadowUnder(const Scene::Vector3 &at, float table, float radius,
                                const BlobLook &look) {
  const float height = std::max(0.0f, static_cast<float>(at.y) - table);
  if (look.fadesBy <= 0 || height >= look.fadesBy || radius <= 0)
    return std::nullopt;
  const float fading = 1 - height / look.fadesBy;
  const auto alpha = static_cast<std::uint8_t>(std::lround(look.darkest * fading));
  if (alpha == 0)
    return std::nullopt;
  const float wide = radius * (1 + look.widens * height);
  return Blob{.where = lyingAt({at.x, Scene::Scalar(table + look.lift), at.z}, wide),
              .alpha = alpha};
}

Scene::Transform lyingAt(const Scene::Vector3 &centre, float radius) {
  // (the disc's x along the table's x, its y along -z, its face up)
  const Scene::Scalar r(radius), none(0);
  return Scene::Transform::fromAxes({r, none, none}, {none, none, -r}, {none, r, none}, centre);
}

Scene::Transform facing(const Scene::Camera &camera, const Scene::Vector3 &centre, float radius) {
  const Scene::Vector3 forward = (camera.target - camera.eye).normalised();
  const Scene::Vector3 right = forward.cross(camera.up).normalised();
  const Scene::Vector3 up = right.cross(forward);
  const Scene::Scalar r(radius);
  return Scene::Transform::fromAxes(right * r, up * r, -forward * r, centre);
}

} // namespace ScratchPadd::Effects
