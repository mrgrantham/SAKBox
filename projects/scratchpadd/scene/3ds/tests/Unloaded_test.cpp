#include "Unloaded.hpp"

#include <gtest/gtest.h>

#include <functional>
#include <string>

namespace ScratchPadd::Scene {
namespace {

// What's been freed so far, by letter
class UnloadedTest : public ::testing::Test {
protected:
  void unload(char letter) {
    unloaded.add([this, letter] { freed += letter; });
  }
  // As endFrame has it: the GPU's done with the frame before, then gets
  // this one
  void endFrame() {
    unloaded.freeDrawn();
    unloaded.frameSent();
  }

  Unloaded unloaded;
  std::string freed;
};

// The GPU may still be drawing the last frame: it's waited for before
// anything of it goes
TEST_F(UnloadedTest, WhatsUnloadedBetweenFramesGoesOnceTheLastIsDrawn) {
  unloaded.frameBegins();
  endFrame();
  unload('a');
  EXPECT_EQ(freed, "");
  unloaded.frameBegins();
  EXPECT_EQ(freed, "");
  endFrame();
  EXPECT_EQ(freed, "a");
}

// A frame's draws are kept until its end: what it drew is there for the GPU
// to draw then, and until it has
TEST_F(UnloadedTest, WhatsUnloadedMidFrameStaysUntilThatFrameIsDrawn) {
  unloaded.frameBegins();
  unload('a');
  endFrame(); // (sent: the GPU only starts on it now)
  EXPECT_EQ(freed, "");
  unloaded.frameBegins();
  unload('b');
  EXPECT_EQ(freed, "");
  endFrame();
  EXPECT_EQ(freed, "a");
  unloaded.frameBegins();
  endFrame();
  EXPECT_EQ(freed, "ab");
}

// Out of memory while a frame's being made: what it may draw stays, and
// what was unloaded before it goes, once
TEST_F(UnloadedTest, FreeingEarlyKeepsWhatTheFrameBeingMadeMayDraw) {
  unload('a');
  unloaded.frameBegins();
  unload('b');
  EXPECT_TRUE(unloaded.freeDrawn());
  EXPECT_EQ(freed, "a");
  EXPECT_FALSE(unloaded.freeDrawn());
  endFrame();
  EXPECT_EQ(freed, "a");
  EXPECT_TRUE(unloaded.freeDrawn());
  EXPECT_EQ(freed, "ab");
}

} // namespace
} // namespace ScratchPadd::Scene
