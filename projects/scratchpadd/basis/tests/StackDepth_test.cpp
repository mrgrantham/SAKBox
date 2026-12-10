#include <ScratchPadd/StackDepth.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstdint>

namespace SD = ScratchPadd::StackDepth;

// A stack of 64 words, painted all through: nothing used yet
TEST(StackDepth, AFreshlyPaintedStackHasUsedNothing) {
  std::array<std::uint32_t, 64> stack{};
  SD::paint(stack.data(), stack.size());
  const SD::Reading reading = SD::read({"t", stack.data(), sizeof stack});
  EXPECT_EQ(reading.bytes, 256u);
  EXPECT_EQ(reading.deepest, 0u);
}

// Used from the top down (stacks grow down): the depth is the deepest word
// written, whatever was written above it
TEST(StackDepth, TheDeepestWordWrittenIsTheDepth) {
  std::array<std::uint32_t, 64> stack{};
  SD::paint(stack.data(), stack.size());
  stack[54] = 0; // 10 words from the top
  stack[60] = SD::kPaint + 1;
  EXPECT_EQ(SD::read({"t", stack.data(), sizeof stack}).deepest, 40u);
  stack[3] = 7;
  EXPECT_EQ(SD::read({"t", stack.data(), sizeof stack}).deepest, 244u);
}

// The far end overwritten: all of it used, or run past
TEST(StackDepth, TheFarEndWrittenIsAllOfIt) {
  std::array<std::uint32_t, 16> stack{};
  SD::paint(stack.data(), stack.size());
  stack[0] = 1;
  EXPECT_EQ(SD::read({"t", stack.data(), sizeof stack}).deepest, 64u);
}

// Off a DS nothing is painted or remembered
TEST(StackDepth, PaintingThisThreadOffADsDoesNothing) {
  std::size_t n = 99;
  SD::readAll(n);
  const std::size_t before = n;
  SD::paintThisThread("test");
  SD::readAll(n);
  EXPECT_EQ(n, before);
}
