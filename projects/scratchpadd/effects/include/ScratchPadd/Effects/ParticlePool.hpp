// ParticlePool.hpp - a fixed number of particles, reused: Nystrom's
// Object Pool (Game Programming Patterns, ch. 19) with its free list, each
// live particle moved on once a frame by its own update (the Update Method,
// ch. 10). All of it is made with the pool, so spawning, updating and
// letting go never allocate: a frame's effects can't fragment the heap or
// grow past their budget. When every particle is in use, spawn() gives
// nothing and the effect simply has fewer.
//
//   struct Spark { float left = 1; bool update(float s) { return (left -= s) > 0; } };
//   ParticlePool<Spark, 32> sparks;
//   if (Spark *spark = sparks.spawn()) spark->left = 0.5f;
//   sparks.update(seconds);                       // each frame
//   sparks.forEach([&](const Spark &spark) { ... });  // to draw
//
// A Particle is default-constructible and has `bool update(float seconds)`,
// false once it's done.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace ScratchPadd::Effects {

template <typename Particle, std::size_t Capacity> class ParticlePool {
  static_assert(Capacity > 0 && Capacity < 0xFFFF, "a pool's slots are counted in 16 bits");

public:
  ParticlePool() { clear(); }

  // A particle taken from the free list, fresh (default-made), or nothing
  // when all of them are in use
  Particle *spawn() {
    if (firstFree_ == kNone)
      return nullptr;
    Slot &slot = slots_[firstFree_];
    firstFree_ = slot.nextFree;
    slot.live = true;
    slot.particle = Particle{};
    ++live_;
    return &slot.particle;
  }

  // Each live particle moved on by `seconds`; those done go back on the
  // free list, to be spawned again
  void update(float seconds) {
    for (std::size_t i = 0; i < Capacity; ++i) {
      Slot &slot = slots_[i];
      if (slot.live && !slot.particle.update(seconds))
        letGo(i);
    }
  }

  // `visit` with each live particle
  template <typename Visit> void forEach(Visit &&visit) const {
    for (const Slot &slot : slots_)
      if (slot.live)
        visit(slot.particle);
  }

  // Every particle let go at once
  void clear() {
    for (std::size_t i = 0; i < Capacity; ++i) {
      slots_[i].live = false;
      slots_[i].nextFree = static_cast<std::uint16_t>(i + 1 < Capacity ? i + 1 : kNone);
    }
    firstFree_ = 0;
    live_ = 0;
  }

  std::size_t live() const { return live_; }
  static constexpr std::size_t capacity() { return Capacity; }

private:
  static constexpr std::uint16_t kNone = 0xFFFF;
  // A particle, whether it's in use, and while it isn't, the next free one
  struct Slot {
    Particle particle{};
    bool live = false;
    std::uint16_t nextFree = kNone;
  };

  void letGo(std::size_t i) {
    slots_[i].live = false;
    slots_[i].nextFree = firstFree_;
    firstFree_ = static_cast<std::uint16_t>(i);
    --live_;
  }

  std::array<Slot, Capacity> slots_{};
  std::uint16_t firstFree_ = 0;
  std::size_t live_ = 0;
};

} // namespace ScratchPadd::Effects
