// TestPictures.hpp - the pictures the handheld's tests draw for a person to
// look at: each written as a PPM among the test's outputs, and each
// console's screen in its own font. A picture of a DS's screen drawn on a
// desktop is laid out and drawn in the DS's Silkscreen (the same font data
// the DS draws), so a review sees what a DS shows, not the roomier letters
// a desktop draws.
//
//   const TestPictures::AsConsole asDs(256);
//   Canvas canvas(256, 192);
//   ChoiceScreens::drawBuild(canvas, rows, chosen, icons);
//   TestPictures::writeOut(canvas, "build_256.ppm");
#pragma once

#include <ScratchPadd/Scene/Font.hpp>
#include <ScratchPadd/Scene/Types.hpp>

#include <span>
#include <string>

namespace CosmicHex::Handheld::TestPictures {

// Pixels (rows from the top) written as `name` among the test's outputs
// (TEST_UNDECLARED_OUTPUTS_DIR; nothing when it isn't set)
void writePixels(std::span<const ScratchPadd::Scene::Colour> pixels, int width, int height,
                 const std::string &name);
// A picture (a Canvas, a MenuPicture, a BoardPicture) written out so
template <typename Picture> void writeOut(const Picture &picture, const std::string &name) {
  writePixels(picture.pixels(), picture.width(), picture.height(), name);
}

// The font of a console whose screen is `width` wide: the DS's Silkscreen
// up to 256, the 3DS's Orbitron wider
const ScratchPadd::Scene::Font &consoleFont(int width);
// While one lives, words are measured, laid out and drawn as on the
// console whose screen is `width` wide, in its font (Font::PlatformAs):
// made before the screen, the Canvas and their layouts
class AsConsole {
public:
  explicit AsConsole(int width) : font_(consoleFont(width)) {}

private:
  ScratchPadd::Scene::Font::PlatformAs font_;
};

} // namespace CosmicHex::Handheld::TestPictures
