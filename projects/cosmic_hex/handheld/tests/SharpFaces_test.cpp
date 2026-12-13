// SharpFaces_test.cpp - a desktop's faces drawn at the window's size
// (SharpFaces.hpp): the size from the tile's pixels, redrawn as it changes,
// a few a frame, the sizes drawn kept

#include <CosmicHex/Handheld/SharpFaces.hpp>

#include <gtest/gtest.h>

#include <set>
#include <vector>

using namespace CosmicHex::Handheld;

// A power of two at or over the tile, within the bounds
TEST(SharpFaces, TheSizeFitsTheTile) {
  EXPECT_EQ(FaceSharpness::sizeFor(40), 128);
  EXPECT_EQ(FaceSharpness::sizeFor(128), 128);
  EXPECT_EQ(FaceSharpness::sizeFor(129), 256);
  EXPECT_EQ(FaceSharpness::sizeFor(300), 512);
  EXPECT_EQ(FaceSharpness::sizeFor(5000), 512);
}

// A bigger window (or a zoom in) asks for a bigger size at once; a little
// smaller keeps it (no redrawing as the camera eases), much smaller drops it
TEST(SharpFaces, RedrawnOnlyWhenTheTileOutgrowsItOrShrinksWellUnder) {
  FaceSharpness sharpness;
  EXPECT_TRUE(sharpness.update(150));
  EXPECT_EQ(sharpness.size(), 256);
  EXPECT_FALSE(sharpness.update(200));
  EXPECT_FALSE(sharpness.update(120)); // (smaller, but over 40% of 256)
  EXPECT_TRUE(sharpness.update(400));  // (the window made bigger)
  EXPECT_EQ(sharpness.size(), 512);
  EXPECT_FALSE(sharpness.update(260));
  EXPECT_TRUE(sharpness.update(150)); // (the window made much smaller)
  EXPECT_EQ(sharpness.size(), 256);
}

// The tile's pixels from the camera and the view: twice as tall a view (a
// Retina screen, a bigger window), twice the pixels; twice as far, half
TEST(SharpFaces, TheTilesPixelsFromTheCamera) {
  ScratchPadd::Scene::Camera camera;
  camera.eye = {0, 8, 6};
  camera.target = {0, 0, 0};
  camera.fieldOfView = 40;
  const float near = tilePixelsAcross(camera, 700);
  EXPECT_GT(near, 50);
  EXPECT_NEAR(tilePixelsAcross(camera, 1400), 2 * near, 0.01f);
  camera.eye = {0, 16, 12};
  EXPECT_NEAR(tilePixelsAcross(camera, 700), near / 2, 0.01f);
}

namespace {
// Pictures as numbers: what was drawn and given back
struct Fake {
  std::vector<std::pair<int, int>> drawn; // (face, size)
  std::vector<int> dropped;               // (the picture's size)
  SharpFaces<int> faces{4,
                        [this](int face, int size) {
                          drawn.emplace_back(face, size);
                          return size;
                        },
                        [this](const int &picture) { dropped.push_back(picture); },
                        2L * 256 * 256}; // (two faces of 256 a frame, one of 512)
};
} // namespace

// A size asked for is drawn a few faces a frame, the faces shown as they
// were (none, at first) until every one is ready
TEST(SharpFaces, DrawnAFewAFrameShownWhenAllAreReady) {
  Fake fake;
  fake.faces.want(256);
  fake.faces.step();
  EXPECT_EQ(fake.drawn.size(), 2u);
  EXPECT_EQ(fake.faces.current(), nullptr);
  fake.faces.step();
  ASSERT_NE(fake.faces.current(), nullptr);
  EXPECT_EQ(fake.faces.currentSize(), 256);
  EXPECT_TRUE(fake.faces.ready());
  fake.faces.step(); // (nothing more to draw)
  EXPECT_EQ(fake.drawn.size(), 4u);
  // A new size: the old faces shown while it's drawn (a face of 512 a
  // frame, its pixels the most a frame draws)
  fake.faces.want(512);
  for (int frame = 0; frame < 3; ++frame) {
    fake.faces.step();
    EXPECT_EQ(fake.faces.currentSize(), 256);
  }
  fake.faces.step();
  EXPECT_EQ(fake.faces.currentSize(), 512);
  EXPECT_EQ(fake.drawn.size(), 8u);
  EXPECT_TRUE(fake.dropped.empty()); // (two sizes kept)
}

// Back to a size kept: at once, nothing drawn; a third size gives back the
// one used longest ago (its every face), never the one shown
TEST(SharpFaces, SizesKeptAndTheOldestGivenBack) {
  Fake fake;
  for (int size : {256, 512}) {
    fake.faces.want(size);
    while (!fake.faces.ready())
      fake.faces.step();
  }
  const std::size_t drawn = fake.drawn.size();
  fake.faces.want(256);
  fake.faces.step();
  EXPECT_EQ(fake.drawn.size(), drawn);
  EXPECT_EQ(fake.faces.currentSize(), 256);
  fake.faces.want(128);
  fake.faces.step(); // (all four of 128 in a frame)
  EXPECT_EQ(fake.faces.currentSize(), 128);
  EXPECT_EQ(fake.dropped, (std::vector<int>{512, 512, 512, 512}));
}
