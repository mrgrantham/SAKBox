#include "Spares.hpp"

#include <gtest/gtest.h>

#include <optional>
#include <string>

namespace ScratchPadd::Scene {
namespace {

// Spares here are letters, a capital one bigger than a small one
class SparesTest : public ::testing::Test {
protected:
  void gpuFinished() {
    spares.gpuFinished([this](char letter) { freed += letter; });
  }
  std::optional<char> takeSmall() {
    return spares.take([](char letter) { return letter >= 'a'; });
  }

  Spares<char> spares;
  std::string freed;
};

// The GPU may still be reading it for the last frame
TEST_F(SparesTest, OneIsTakenOnlyOnceTheGpuHasFinished) {
  spares.add('a');
  EXPECT_EQ(takeSmall(), std::nullopt);
  gpuFinished();
  EXPECT_EQ(takeSmall(), 'a');
  EXPECT_EQ(takeSmall(), std::nullopt);
}

// What's replaced every frame swaps between two, none made again
TEST_F(SparesTest, ReplacedEveryFrameTwoAreEnough) {
  char shown = 'a', next = 'b';
  std::string made{shown};
  for (int frame = 0; frame < 10; ++frame) {
    std::optional<char> other = takeSmall();
    if (!other) {
      other = next++;
      made += *other;
    }
    spares.add(shown);
    shown = *other;
    gpuFinished(); // (as the frame's sent: it's done with the one before)
  }
  EXPECT_EQ(made, "ab");
  EXPECT_EQ(freed, "");
}

// What's replaced once leaves nothing behind
TEST_F(SparesTest, OneNotTakenByTheNextFrameIsFreed) {
  spares.add('a');
  gpuFinished();
  EXPECT_EQ(freed, "");
  gpuFinished();
  EXPECT_EQ(freed, "a");
  gpuFinished();
  EXPECT_EQ(freed, "a");
}

TEST_F(SparesTest, OnlyOneThatFitsIsTaken) {
  spares.add('A');
  spares.add('b');
  gpuFinished();
  EXPECT_EQ(takeSmall(), 'b');
  EXPECT_EQ(takeSmall(), std::nullopt);
}

// Out of memory, with the GPU waited for: all of them go, once
TEST_F(SparesTest, AllCanBeFreed) {
  const auto freeAll = [this] { return spares.freeAll([this](char letter) { freed += letter; }); };
  spares.add('a');
  gpuFinished();
  spares.add('b');
  EXPECT_TRUE(freeAll());
  EXPECT_EQ(freed, "ab");
  EXPECT_FALSE(freeAll());
}

} // namespace
} // namespace ScratchPadd::Scene
