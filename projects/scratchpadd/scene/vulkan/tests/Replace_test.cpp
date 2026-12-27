// A picture replaced on Vulkan goes with the frame that draws it: nothing waits
// for the GPU, and nothing's sent to it, but what a frame does anyway. That
// can't be seen in the pixels (Renderer_test reads those), only in how long a
// frame takes, so the calls themselves are counted: Vulkan's functions are
// volk's pointers, and the test puts its own in place of those that wait, send
// or take memory. Hidden windows; without a display it's skipped.
#include <ExpectedCapabilities/ExpectedCapabilities.hpp>
#include <ScratchPadd/Scene/Desktop/Desktop.hpp>
#include <ScratchPadd/Scene/Desktop/Display.hpp>
#include <ScratchPadd/Scene/MeshData.hpp>
#include <ScratchPadd/Scene/Scene.hpp>
#include <ScratchPadd/Scene/Vulkan/Vulkan.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <ostream>
#include <tuple>
#include <vector>

using namespace ScratchPadd::Scene;

namespace {

struct Calls {
  int waits = 0;       // for the GPU
  int submits = 0;     // of work to it
  int allocations = 0; // of its memory
  bool operator==(const Calls &) const = default;
};
std::ostream &operator<<(std::ostream &out, const Calls &calls) {
  return out << calls.waits << " waits, " << calls.submits << " submits, " << calls.allocations
             << " allocations";
}
Calls counted;

PFN_vkWaitForFences waitForFences = nullptr;
PFN_vkQueueWaitIdle queueWaitIdle = nullptr;
PFN_vkDeviceWaitIdle deviceWaitIdle = nullptr;
PFN_vkQueueSubmit queueSubmit = nullptr;
PFN_vkAllocateMemory allocateMemory = nullptr;

VKAPI_ATTR VkResult VKAPI_CALL countedWaitForFences(VkDevice device, std::uint32_t count,
                                                    const VkFence *fences, VkBool32 all,
                                                    std::uint64_t timeout) {
  ++counted.waits;
  return waitForFences(device, count, fences, all, timeout);
}
VKAPI_ATTR VkResult VKAPI_CALL countedQueueWaitIdle(VkQueue queue) {
  ++counted.waits;
  return queueWaitIdle(queue);
}
VKAPI_ATTR VkResult VKAPI_CALL countedDeviceWaitIdle(VkDevice device) {
  ++counted.waits;
  return deviceWaitIdle(device);
}
VKAPI_ATTR VkResult VKAPI_CALL countedQueueSubmit(VkQueue queue, std::uint32_t count,
                                                  const VkSubmitInfo *submits, VkFence fence) {
  ++counted.submits;
  return queueSubmit(queue, count, submits, fence);
}
VKAPI_ATTR VkResult VKAPI_CALL countedAllocateMemory(VkDevice device,
                                                     const VkMemoryAllocateInfo *info,
                                                     const VkAllocationCallbacks *allocator,
                                                     VkDeviceMemory *memory) {
  ++counted.allocations;
  return allocateMemory(device, info, allocator, memory);
}

// The calls made while `use` runs
Calls callsIn(const std::function<void()> &use) {
  waitForFences = vkWaitForFences;
  queueWaitIdle = vkQueueWaitIdle;
  deviceWaitIdle = vkDeviceWaitIdle;
  queueSubmit = vkQueueSubmit;
  allocateMemory = vkAllocateMemory;
  vkWaitForFences = countedWaitForFences;
  vkQueueWaitIdle = countedQueueWaitIdle;
  vkDeviceWaitIdle = countedDeviceWaitIdle;
  vkQueueSubmit = countedQueueSubmit;
  vkAllocateMemory = countedAllocateMemory;
  counted = {};
  use();
  vkWaitForFences = waitForFences;
  vkQueueWaitIdle = queueWaitIdle;
  vkDeviceWaitIdle = deviceWaitIdle;
  vkQueueSubmit = queueSubmit;
  vkAllocateMemory = allocateMemory;
  return counted;
}

constexpr int kSide = 16;
const Colour kRed{200, 0, 0}, kGreen{0, 200, 0}, kBlue{0, 0, 200};

// A window with a square in its middle, showing a texture
class VulkanReplaceTest : public testing::Test {
protected:
  void SetUp() override {
    if (!display_.isOpen())
      SKIP_OR_FAIL_WITHOUT("display", "no window to draw in: " + display_.error());
    renderer_.emplace(display_);
    const std::array<TexCoord, 4> uvs{{{0, 1}, {1, 1}, {1, 0}, {0, 0}}};
    square_ = renderer_->load(
        MeshBuilder().quad({-1, -1, 0}, {1, -1, 0}, {1, 1, 0}, {-1, 1, 0}, {}, uvs).data());
    texture_ =
        renderer_->load(TextureImage{kSide, kSide, std::vector<Colour>(kSide * kSide, kRed)});
  }

  void begin() { renderer_->beginFrame({.eye = {0, 0, 5}}, {}); }
  void draw(float x = 0) {
    renderer_->draw(square_, Transform::translation({x, 0, 0}),
                    {.shading = Material::Shading::Unlit, .texture = texture_});
  }
  void frame() {
    begin();
    draw();
    renderer_->endFrame();
  }
  // The whole picture in one colour, or `rows` of it from `firstRow`
  void replace(Colour colour, int rows = kSide, int firstRow = 0) {
    const std::vector<Colour> pixels(static_cast<std::size_t>(kSide * rows), colour);
    EXPECT_TRUE(renderer_->replace(texture_, TextureImage{kSide, rows, pixels}, firstRow));
  }
  // (the window's own size: Windows makes none as narrow as was asked for)
  Colour middle() const {
    return Desktop::readPixel(*renderer_, static_cast<float>(display_.width()) / 2,
                              static_cast<float>(display_.height()) / 2);
  }

  Display display_{160, 120, "Replace_test", false};
  std::optional<Renderer> renderer_;
  Mesh square_;
  Texture texture_;
};

} // namespace

TEST_F(VulkanReplaceTest, BetweenFramesItWaitsForNothing) {
  // (the first replaced makes the buffer its rows are sent from)
  frame();
  replace(kBlue);
  frame();
  const Calls plain = callsIn([&] { frame(); });
  EXPECT_EQ(middle(), kBlue);

  for (const auto &[colour, rows, firstRow] :
       {std::tuple{kGreen, kSide, 0}, std::tuple{kRed, kSide / 2, kSide / 4}}) {
    EXPECT_EQ(callsIn([&] { replace(colour, rows, firstRow); }), Calls{});
    EXPECT_EQ(callsIn([&] { frame(); }), plain);
    EXPECT_EQ(middle(), colour);
  }
}

// One the frame has drawn already gets another image, which takes memory, and
// still nothing waits
TEST_F(VulkanReplaceTest, InTheMiddleOfAFrameItWaitsForNothing) {
  frame();
  Calls plain = callsIn([&] { frame(); });
  Calls replacing = callsIn([&] {
    begin();
    draw(-3);
    replace(kGreen);
    draw();
    replace(kBlue, kSide / 2);
    draw(3);
    renderer_->endFrame();
  });
  EXPECT_EQ(middle(), kGreen);
  EXPECT_GT(replacing.allocations, 0);
  plain.allocations = replacing.allocations = 0;
  EXPECT_EQ(replacing, plain);
}
