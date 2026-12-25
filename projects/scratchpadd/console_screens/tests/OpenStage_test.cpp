// A desktop's window that can't open: openStage says why and leaves no stage,
// for the app to stop. GLFW is asked for a platform a Mac hasn't got, so it
// starts no more than it does on a machine without a display.
#include <ScratchPadd/ConsoleScreens/DesktopScreens.hpp>

#include <GLFW/glfw3.h>
#include <gtest/gtest.h>

#include <optional>
#include <string>

using namespace ScratchPadd;
using namespace ScratchPadd::ConsoleScreens;

namespace {

class OpenStageTest : public testing::TestWithParam<WindowLayout> {};

} // namespace

TEST_P(OpenStageTest, SaysWhyTheWindowCannotOpen) {
  glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_X11);
  placeWindow({.title = "OpenStage_test", .layout = GetParam()});
  std::optional<Scene::Display> stage;
  testing::internal::CaptureStderr();
  openStage(stage, 400, 240);
  const std::string said = testing::internal::GetCapturedStderr();
  EXPECT_FALSE(stage);
  EXPECT_NE(stageError(), "");
  EXPECT_NE(said.find("No window: " + stageError()), std::string::npos) << said;
  // (what the app may still ask before it stops)
  EXPECT_FALSE(keepRunning());
  EXPECT_FALSE(docksPanels());
  EXPECT_FALSE(keyboard());
}

INSTANTIATE_TEST_SUITE_P(BothLayouts, OpenStageTest,
                         testing::Values(WindowLayout::Desktop, WindowLayout::TwoScreens),
                         [](const auto &layout) {
                           return layout.param == WindowLayout::Desktop ? "Desktop" : "TwoScreens";
                         });
