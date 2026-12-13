#include <ScratchPadd/Effects/ParticlePool.hpp>

#include <gtest/gtest.h>

#include <cstdlib>
#include <new>

// Every allocation counted, to check the pool makes none once it's made
namespace {
std::size_t gAllocations = 0;
}
void *operator new(std::size_t size) {
  ++gAllocations;
  if (void *memory = std::malloc(size == 0 ? 1 : size))
    return memory;
  throw std::bad_alloc();
}
void operator delete(void *memory) noexcept { std::free(memory); }
void operator delete(void *memory, std::size_t) noexcept { std::free(memory); }

using ScratchPadd::Effects::ParticlePool;

namespace {
// A particle that lasts a while
struct Spark {
  float left = 1;
  int id = 0;
  bool update(float seconds) { return (left -= seconds) > 0; }
};
} // namespace

TEST(ParticlePool, SpawnsUpToItsBudgetThenNothing) {
  ParticlePool<Spark, 4> pool;
  EXPECT_EQ(pool.capacity(), 4u);
  for (int i = 0; i < 4; ++i)
    EXPECT_NE(pool.spawn(), nullptr);
  EXPECT_EQ(pool.live(), 4u);
  EXPECT_EQ(pool.spawn(), nullptr); // (full: the effect has fewer, nothing grows)
  EXPECT_EQ(pool.live(), 4u);
}

TEST(ParticlePool, ASpawnedParticleIsFresh) {
  ParticlePool<Spark, 1> pool;
  Spark *spark = pool.spawn();
  spark->left = 0.1f;
  spark->id = 7;
  pool.update(0.2f); // (done: let go)
  Spark *again = pool.spawn();
  ASSERT_EQ(again, spark); // (the same slot, reused)
  EXPECT_EQ(again->left, 1);
  EXPECT_EQ(again->id, 0);
}

TEST(ParticlePool, UpdateLetsGoOfTheDoneOnesOnly) {
  ParticlePool<Spark, 8> pool;
  pool.spawn()->left = 0.5f;
  pool.spawn()->left = 2;
  pool.spawn()->left = 0.25f;
  pool.update(0.3f);
  EXPECT_EQ(pool.live(), 2u);
  pool.update(0.3f);
  EXPECT_EQ(pool.live(), 1u);
  float left = 0;
  pool.forEach([&](const Spark &spark) { left = spark.left; });
  EXPECT_NEAR(left, 1.4f, 1e-5f);
  pool.update(2);
  EXPECT_EQ(pool.live(), 0u);
}

TEST(ParticlePool, ReusesItsSlotsWithoutEnd) {
  ParticlePool<Spark, 3> pool;
  // Many more particles than slots, over many frames: each frame two are
  // spawned and each lasts two frames, so it's never past its budget
  int spawned = 0;
  for (int frame = 0; frame < 1000; ++frame) {
    for (int i = 0; i < 2; ++i)
      if (Spark *spark = pool.spawn()) {
        spark->left = 0.015f;
        ++spawned;
      }
    EXPECT_LE(pool.live(), 3u);
    pool.update(0.01f);
  }
  EXPECT_GT(spawned, 1000);
}

TEST(ParticlePool, ClearLetsGoOfThemAll) {
  ParticlePool<Spark, 5> pool;
  for (int i = 0; i < 5; ++i)
    pool.spawn();
  pool.clear();
  EXPECT_EQ(pool.live(), 0u);
  int count = 0;
  pool.forEach([&](const Spark &) { ++count; });
  EXPECT_EQ(count, 0);
  for (int i = 0; i < 5; ++i)
    EXPECT_NE(pool.spawn(), nullptr);
}

TEST(ParticlePool, ItsMemoryIsItsParticlesAndALittleMore) {
  struct Big {
    float values[12];
    bool update(float) { return true; }
  };
  // (each slot its particle, whether it's live and the next free one)
  EXPECT_LE(sizeof(ParticlePool<Big, 48>), 48 * (sizeof(Big) + 4) + 16);
}

TEST(ParticlePool, NeverAllocates) {
  auto *pool = new ParticlePool<Spark, 64>; // (made once: the one allocation)
  const std::size_t before = gAllocations;
  for (int frame = 0; frame < 200; ++frame) {
    for (int i = 0; i < 5; ++i)
      if (Spark *spark = pool->spawn())
        spark->left = 0.05f * static_cast<float>(i + 1);
    pool->update(1.0f / 60);
    pool->forEach([](const Spark &) {});
  }
  pool->clear();
  EXPECT_EQ(gAllocations, before);
  delete pool;
}
