// ImGui on a window (DebugUi.hpp), with the backend the build uses: drawn over
// its own window's frames, whichever other windows are open. Hidden windows,
// their pixels read back; without a display the test's skipped.
#include <ExpectedCapabilities/ExpectedCapabilities.hpp>
#include <ScratchPadd/DebugUi/DebugUi.hpp>
#include <ScratchPadd/Scene/Desktop/Desktop.hpp>
#include <ScratchPadd/Scene/Desktop/Display.hpp>
#include <ScratchPadd/Scene/Scene.hpp>

#include "imgui.h"
#include <gtest/gtest.h>

#include <optional>

using namespace ScratchPadd;
using Scene::Colour;

namespace {

// The middle of `renderer`'s last frame
Colour middle(const Scene::Renderer &renderer, const Scene::Display &display) {
  return Scene::Desktop::readPixel(renderer, static_cast<float>(display.width()) / 2,
                                   static_cast<float>(display.height()) / 2);
}

void emptyFrame(Scene::Renderer &renderer, Colour background) {
  renderer.beginFrame({}, Scene::Environment{.background = background});
  renderer.endFrame();
}

} // namespace

// A panel goes in its own window with another opened since, and drawn in
// before each of its frames (on OpenGL what ImGui draws with was made in that
// one, and its own window showed no panel); and it's let go of while the
// other's the last drawn in, which goes on
TEST(DebugUiTest, ThePanelIsInItsOwnWindow) {
  Scene::Display display{320, 240, "DebugUi_test", false};
  if (!display.isOpen())
    SKIP_OR_FAIL_WITHOUT("display", "no window to draw in: " + display.error());
  Scene::Renderer renderer(display);
  std::optional<DebugUi::Ui> ui(std::in_place, display);
  Scene::Display other{320, 240, "DebugUi_test, another", false};
  ASSERT_TRUE(other.isOpen()) << other.error();
  Scene::Renderer another(other);

  const Colour blue{0, 0, 200}, green{0, 200, 0}, red{200, 0, 0};
  for (int i = 0; i < 4; ++i) {
    SCOPED_TRACE(testing::Message() << "frame " << i);
    emptyFrame(another, green);
    EXPECT_EQ(middle(another, other), green);
    ui->newFrame();
    ImGui::GetBackgroundDrawList()->AddRectFilled({100, 60}, {220, 180},
                                                  IM_COL32(red.r, red.g, red.b, 255));
    emptyFrame(renderer, blue);
    EXPECT_EQ(middle(renderer, display), red);
  }

  emptyFrame(another, green);
  ui.reset();
  emptyFrame(another, green);
  EXPECT_EQ(middle(another, other), green);
  emptyFrame(renderer, blue);
  EXPECT_EQ(middle(renderer, display), blue); // (no panel any more)
}
