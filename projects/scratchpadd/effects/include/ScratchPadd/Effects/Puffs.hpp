// Puffs.hpp - small puffs of dust (Puffs): a burst of motes thrown out low
// over a table from where something touched it, slowing as the air takes
// them, swelling and fading, gone within a second. Each mote is a particle
// in a fixed pool (ParticlePool), so a frame's puffs never allocate and
// never pass their budget; an app draws each mote as it likes (a soft disc
// facing the camera: ShadowBlob.hpp's softDisc).
//
//   Puffs<48> dust;
//   dust.puff({x, 0, z}, {.motes = 8, .speed = 0.8f});   // where a die lands
//   dust.update(seconds);                                // each frame
//   dust.forEach([&](const Mote &mote) {
//     draw(disc, billboard(camera, mote.at, mote.size()), mote.opacity());
//   });
#pragma once

#include <ScratchPadd/Effects/ParticlePool.hpp>

#include <cstddef>
#include <cstdint>

namespace ScratchPadd::Effects {

// A point in the world, in floats (a scene's Vector3 can be fixed point)
struct Point {
  float x = 0, y = 0, z = 0;
};

// One mote of dust: where it is and how it moves, how old it is, and how it
// grows. Its update is the Update Method's: it moves itself on a step and
// says whether it's still there
struct Mote {
  Point at, velocity;
  float age = 0, life = 0.5f;             // (seconds)
  float sizeFrom = 0.05f, sizeTo = 0.15f; // (its radius, world units)
  float drag = 5;                         // (of its speed lost a second, as a share)
  float rise = 0;                         // (upward, units a second a second: warm dust lifts)

  bool update(float seconds);
  // How far through its life, 0 to 1
  float through() const;
  // Its radius now: quickly out to most of its size, then slowly the rest
  float size() const;
  // How solid it shows, 0 to 1: in at once, thinning quickly as it goes
  float opacity() const;
};

// How a puff looks: how many motes, how fast they're thrown out (along the
// table, each its own way round), how much upward, how long they last, and
// their size from and to
struct PuffLook {
  int motes = 8;
  float speed = 0.8f, up = 0.25f;
  float life = 0.5f;
  float sizeFrom = 0.05f, sizeTo = 0.15f;
  float drag = 5, rise = 0.3f;
};

// Mote `i` of a puff `look` at `at`, its way round turned by `turn`
// radians: what Puffs::puff spawns
Mote moteOf(Point at, const PuffLook &look, int i, float turn);

// The motes thrown out evenly round `at` (a little turned each puff, so no
// two look the same), as many as the pool has room for
template <std::size_t Capacity> class Puffs {
public:
  // A puff at `at`; how many motes it got (fewer when the pool is full)
  int puff(Point at, const PuffLook &look = {}) {
    int made = 0;
    for (int i = 0; i < look.motes; ++i) {
      Mote *mote = pool_.spawn();
      if (!mote)
        break;
      *mote = moteOf(at, look, i, turn_);
      ++made;
    }
    turn_ += 0.37f; // (radians: the next puff's motes thrown between these)
    return made;
  }
  void update(float seconds) { pool_.update(seconds); }
  template <typename Visit> void forEach(Visit &&visit) const { pool_.forEach(visit); }
  void clear() { pool_.clear(); }
  std::size_t live() const { return pool_.live(); }
  static constexpr std::size_t capacity() { return Capacity; }

private:
  ParticlePool<Mote, Capacity> pool_;
  float turn_ = 0;
};

} // namespace ScratchPadd::Effects
