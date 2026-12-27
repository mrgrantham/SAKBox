// What the desktop backends keep of what's loaded (Loaded.hpp), found by its
// handle. No window
#include <ScratchPadd/Scene/Desktop/Loaded.hpp>
#include <ScratchPadd/Scene/MeshData.hpp>
#include <ScratchPadd/Scene/Scene.hpp>

#include <gtest/gtest.h>

#include <vector>

using namespace ScratchPadd::Scene;

namespace {

// As a backend has it: the GPU's name for it, 0 once it's unloaded
struct Thing {
  int name = 0;
  explicit operator bool() const { return name != 0; }
};

} // namespace

TEST(LoadedTest, AHandleFindsWhatItNames) {
  std::vector<Thing> things{{7}, {8}, {9}};
  EXPECT_EQ(findLoaded(things, Mesh{1}), &things[0]);
  EXPECT_EQ(findLoaded(things, Mesh{3}), &things[2]);
  const std::vector<Thing> &unchanging = things;
  EXPECT_EQ(findLoaded(unchanging, Texture{2}), &things[1]);
}

TEST(LoadedTest, AHandleOfNothingFindsNothing) {
  std::vector<Thing> things{{7}, {8}};
  EXPECT_EQ(findLoaded(things, Mesh{}), nullptr);
  EXPECT_EQ(findLoaded(things, Mesh{3}), nullptr);
  std::vector<Thing> none;
  EXPECT_EQ(findLoaded(none, Mesh{1}), nullptr);
}

TEST(LoadedTest, WhatsUnloadedIsntFoundAndTheRestKeepTheirPlaces) {
  std::vector<Thing> things{{7}, {8}};
  *findLoaded(things, Mesh{1}) = {};
  EXPECT_EQ(findLoaded(things, Mesh{1}), nullptr);
  EXPECT_EQ(findLoaded(things, Mesh{2}), &things[1]);
}

// (Metal keeps its textures as pointers)
TEST(LoadedTest, PointersAreFoundTheSame) {
  int texture = 0;
  std::vector<int *> textures{&texture, nullptr};
  ASSERT_NE(findLoaded(textures, Texture{1}), nullptr);
  EXPECT_EQ(*findLoaded(textures, Texture{1}), &texture);
  EXPECT_EQ(findLoaded(textures, Texture{2}), nullptr);
}

TEST(MeshFactsTest, AreTheMeshs) {
  MeshBuilder builder;
  builder.quad({1, 0, 0}, {3, 0, 0}, {3, 2, 0}, {1, 2, 0}, Colour{255, 255, 255});
  const MeshFacts solid = factsOf(builder.data());
  EXPECT_FALSE(solid.translucent);
  EXPECT_FALSE(solid.doubleSided);
  EXPECT_EQ(solid.cost, costOf(builder.data()));
  EXPECT_GT(solid.cost.polygons, 0u);
  EXPECT_EQ(solid.bounds.centre, (Vector3{2, 1, 0}));

  builder.quad({1, 0, 1}, {3, 0, 1}, {3, 2, 1}, {1, 2, 1}, Colour{255, 255, 255, 100});
  MeshData data = builder.data();
  data.doubleSided = true;
  const MeshFacts seeThrough = factsOf(data);
  EXPECT_TRUE(seeThrough.translucent);
  EXPECT_TRUE(seeThrough.doubleSided);
}
