// ImGui on Metal leaves nothing autoreleased for its caller's pool, which a C++
// app hasn't got (LeakedWithoutAPool.hpp): this test has none of its own.
#include <ExpectedCapabilities/ExpectedCapabilities.hpp>
#include <ScratchPadd/DebugUi/DebugUi.hpp>
#include <ScratchPadd/Scene/Desktop/Display.hpp>
#include <ScratchPadd/Scene/Scene.hpp>

#include <LeakedWithoutAPool.hpp>

#include "imgui.h"
#include <gtest/gtest.h>

#include <optional>
#include <string>
#include <vector>

using namespace ScratchPadd;
using Scene::Metal::leakedWithoutAPool;

TEST(ImGuiPoolsTest, ImGuiLeavesNothingForItsCallersPool) {
  const std::vector<std::string> nothing;
  Scene::Display display{320, 240, "ImGuiPools_test", false};
  if (!display.isOpen())
    SKIP_OR_FAIL_WITHOUT("display", "no window to draw in: " + display.error());
  leakedWithoutAPool([] {});
  ASSERT_EQ(leakedWithoutAPool([] {}), nothing);

  Scene::Renderer renderer(display);
  std::optional<DebugUi::Ui> ui;
  EXPECT_EQ(leakedWithoutAPool([&] { ui.emplace(display); }), nothing);
  // (the first frame makes the font's texture and the pipeline)
  for (int i = 0; i < 3; ++i) {
    SCOPED_TRACE(testing::Message() << "frame " << i);
    EXPECT_EQ(leakedWithoutAPool([&] {
                ui->newFrame();
                ImGui::Begin("a panel");
                ImGui::TextUnformatted("words");
                ImGui::End();
                renderer.beginFrame({}, {});
                renderer.endFrame();
              }),
              nothing);
  }
  EXPECT_EQ(leakedWithoutAPool([&] { ui.reset(); }), nothing);
}
