// ConsoleScreens.hpp - the few calls an app makes that differ by console
// (the DS and the 3DS): setting up their graphics, opening the top screen
// (the stage), whether the app should keep running, waiting for the
// screen's refresh, putting a picture (a Canvas's pixels, say) on the
// bottom screen, and where it's touched. Made for Cosmic Hex (they were
// #ifs through its app) and moved here for every app. Header only on the
// consoles: it includes the console's own headers, so it's built by their
// Makefiles. On a desktop the same calls show the two screens in one
// window (DesktopScreens.hpp), so the consoles' app runs on a Mac too.
//
//   openStage(stage, 400, 240);                  // the top screen's Display
//   BottomScreen bottom;                         // set up once
//   bottom.present(width, height, colourAt);     // when the picture changes
//   const Input::Touch touch = bottom.touched(pad.touch);
#pragma once

#if !defined(__NDS__) && !defined(__3DS__)
#include <ScratchPadd/ConsoleScreens/DesktopScreens.hpp>
#else

#include <ScratchPadd/Input/Gamepad.hpp>
#include <ScratchPadd/Input/Keyboard.hpp>
#include <ScratchPadd/Scene/Types.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>

#if defined(__NDS__)
#include <ScratchPadd/Canvas/Pixel.hpp>

#include <nds.h>
#else
#include <3ds.h>
#endif

namespace ScratchPadd::ConsoleScreens {

// The console's graphics, set up for as long as one lives (the 3DS's gfx
// library; the DS needs nothing): made first in main, before the screens
class Graphics {
public:
  Graphics() {
#if !defined(__NDS__)
    gfxInitDefault();
#endif
  }
  ~Graphics() {
#if !defined(__NDS__)
    gfxExit();
#endif
  }
  Graphics(const Graphics &) = delete;
  Graphics &operator=(const Graphics &) = delete;
};

// The top screen, where the scene layer draws (its size is the console's)
template <typename Display>
void openStage(std::optional<Display> &stage, int /*width*/, int /*height*/) {
  stage.emplace();
}

// ...drawn by a renderer a desktop's recording reads (nothing to read here)
template <typename Renderer> void watchStage(Renderer & /*renderer*/) {}

// Where the app draws its stage: on a console, all of its screen, at its
// size (a desktop's own layout: the window beside its dock, at its UI size)
struct StageArea {
  int width = 0, height = 0;
  int scale = 1;
  Scene::Viewport view;
};
inline StageArea stageArea(int width, int height) { return {.width = width, .height = height}; }

// The stage's frame ended and shown (a desktop's own layout draws its docked
// panels first)
template <typename Renderer> void endStageFrame(Renderer &renderer) { renderer.endFrame(); }

// A console's touch screen is its one panel (a desktop's own layout docks
// more beside it)
inline bool docksPanels() { return false; }
inline void presentPanel(int /*panel*/, int /*width*/, int /*height*/,
                         const ScratchPadd::Scene::Colour * /*pixels*/) {}
inline void hidePanel(int /*panel*/) {}
// ...and is where it always is
inline void touchOverStage(bool /*over*/) {}

// A console has no keyboard to lay onto its pad
inline std::optional<Input::Keyboard> keyboard() { return std::nullopt; }

// ...and no mouse beside its stylus (a desktop's: over the stage, where, and
// its buttons)
struct Pointer {
  bool onStage = false;
  float x = 0, y = 0;
  bool left = false, right = false;
  float wheel = 0; // (notches scrolled since the last frame, up and away positive)
};
inline std::optional<Pointer> pointer() { return std::nullopt; }

// False once the system asks the app to end (the 3DS's HOME menu, the DS's
// power management)
inline bool keepRunning() {
#if defined(__NDS__)
  return pmMainLoop();
#else
  return aptMainLoop();
#endif
}

// Waits for the screen's refresh without drawing: on the DS the 3D hardware
// shows the last frame again by itself (the top screen held still). Not
// called on the 3DS, whose frames must be sent (PlatformProfile::
// holdStillFrames)
inline void waitForTheRefresh() {
#if defined(__NDS__)
  swiWaitForVBlank();
#endif
}

// The bottom screen as one picture, written straight to the hardware: the
// DS's 16-bit bitmap background (a picture in its own 16 bits copied as it
// is; 32-bit colours made 16 bits on the way) (VRAM bank C: the scene layer has B, D and
// E), or the 3DS's framebuffer (24-bit, turned a quarter: its rows are the
// screen's columns)
class BottomScreen {
public:
  BottomScreen() {
#if defined(__NDS__)
    // (the bitmap's memory cleared before the screen shows it: what was
    // left in it showed as a strip of noise for a few frames on hardware)
    vramSetBankC(VRAM_C_SUB_BG);
    dmaFillWords(0, BG_GFX_SUB, 256 * 256 * 2);
    videoSetModeSub(MODE_5_2D);
    pixels_ = bgGetGfxPtr(bgInitSub(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0));
#else
    gfxSetDoubleBuffering(GFX_BOTTOM, false);
#endif
  }

  // A picture as it is, `pixels` in rows of `width`: on the DS a tight
  // copy, each pixel read as one word and two written at a time (round
  // 105: per pixel through present() below it took up to 30 ms). Only rows
  // `fromRow` to before `toRow` (the rest as they were), when only those
  // have changed (-1: to the last)
  void present(int width, int height, const ScratchPadd::Scene::Colour *pixels, int fromRow = 0,
               int toRow = -1) {
    if (toRow < 0 || toRow > height)
      toRow = height;
    fromRow = fromRow < 0 ? 0 : fromRow;
#if defined(__NDS__)
    static_assert(sizeof(ScratchPadd::Scene::Colour) == 4);
    // (a vector's data is aligned for any type: its pixels as words, which
    // may alias them)
    using Word [[gnu::may_alias]] = std::uint32_t;
    const auto *from =
        static_cast<const Word *>(__builtin_assume_aligned(static_cast<const void *>(pixels), 4));
    // Red, green and blue bytes (little-endian: red lowest) to 15 bits,
    // bit 15 set
    const auto fifteen = [](std::uint32_t c) {
      return ((c >> 3) & 0x1Fu) | ((c >> 6) & 0x3E0u) | ((c >> 9) & 0x7C00u) | 0x8000u;
    };
    for (int y = fromRow; y < toRow; ++y) {
      auto *to = reinterpret_cast<volatile std::uint32_t *>(pixels_ + y * 256);
      const Word *row = from + static_cast<std::ptrdiff_t>(y) * width;
      for (int x = 0; x + 1 < width; x += 2)
        to[x / 2] = fifteen(row[x]) | (fifteen(row[x + 1]) << 16);
    }
#else
    present(width, height, [pixels](std::size_t i) { return pixels[i]; }, fromRow, toRow);
#endif
  }

#if defined(__NDS__)
  // A picture in the DS's own pixels (Pixel16: a Canvas's on a DS), its
  // rows copied as they are, two pixels a word, each marked opaque (where
  // bit 15 is clear the bitmap shows the backdrop)
  void present(int width, int height, const ScratchPadd::Pixel16 *pixels, int fromRow = 0,
               int toRow = -1) {
    if (toRow < 0 || toRow > height)
      toRow = height;
    fromRow = fromRow < 0 ? 0 : fromRow;
    // (a vector's data is aligned for any type: its pixels as words, which
    // may alias them)
    using Word [[gnu::may_alias]] = std::uint32_t;
    const auto *from =
        static_cast<const Word *>(__builtin_assume_aligned(static_cast<const void *>(pixels), 4));
    for (int y = fromRow; y < toRow; ++y) {
      auto *to = reinterpret_cast<volatile std::uint32_t *>(pixels_ + y * 256);
      const Word *row = from + static_cast<std::ptrdiff_t>(y) * width / 2;
      for (int x = 0; x + 1 < width; x += 2)
        to[x / 2] = row[x / 2] | 0x80008000u;
    }
  }
#endif

  // The picture, `colourAt(i)` the colour of pixel i (rows of `width`):
  // rows `fromRow` to before `toRow` (-1: to the last)
  template <typename ColourAt>
  void present(int width, int height, ColourAt &&colourAt, int fromRow = 0, int toRow = -1) {
    if (toRow < 0 || toRow > height)
      toRow = height;
    fromRow = fromRow < 0 ? 0 : fromRow;
#if defined(__NDS__)
    for (int y = fromRow; y < toRow; ++y)
      for (int x = 0; x < width; ++x) {
        const ScratchPadd::Scene::Colour c = colourAt(static_cast<std::size_t>(y * width + x));
        // (256 a row, the bitmap's width; 15-bit colours with bit 15 set)
        pixels_[y * 256 + x] = static_cast<u16>(RGB15(c.r >> 3, c.g >> 3, c.b >> 3) | BIT(15));
      }
#else
    u16 w = 0, h = 0;
    std::uint8_t *frame = gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, &w, &h);
    for (int y = fromRow; y < toRow; ++y)
      for (int x = 0; x < width; ++x) {
        const ScratchPadd::Scene::Colour c = colourAt(static_cast<std::size_t>(y * width + x));
        std::uint8_t *at = frame + (static_cast<std::size_t>(x) * static_cast<std::size_t>(height) +
                                    static_cast<std::size_t>(height - 1 - y)) *
                                       3;
        at[0] = c.b;
        at[1] = c.g;
        at[2] = c.r;
      }
    gfxFlushBuffers();
#endif
  }

  // Where the screen's touched now: the pad's own touch, on a console
  Input::Touch touched(Input::Touch pads) const { return pads; }

private:
#if defined(__NDS__)
  u16 *pixels_ = nullptr;
#endif
};

} // namespace ScratchPadd::ConsoleScreens

#endif
