// DesktopScreens.hpp - a console's two screens on a desktop, as two
// windows, through the same calls the consoles make (ConsoleScreens.hpp
// includes this off a console): the stage (the top screen) a scene Display
// of its size, the touch panel (the bottom screen) a window of its own
// showing the picture it's given, the mouse in it the stylus, and the
// keyboard laid onto the pad (GamePadd) from whichever of the two has it.
// An app made for the consoles runs on a Mac with nothing of its own
// changed but where it opens its stage; Cosmic Hex's desktop app does.
//
//   ConsoleScreens::placeWindows({.title = "Cosmic Hex", .left = 80, .top = 60});
//   ConsoleScreens::openStage(stage, 400, 240);   // (on the main thread)
//   BottomScreen bottom;                          // its window, at the first picture
#pragma once

#include <ScratchPadd/Input/Gamepad.hpp>
#include <ScratchPadd/Input/Keyboard.hpp>
#include <ScratchPadd/Scene/Desktop/Display.hpp>
#include <ScratchPadd/Scene/Scene.hpp>
#include <ScratchPadd/Scene/Types.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ScratchPadd::ConsoleScreens {

// Where the two windows go on the desktop (the stage's top left, the touch
// panel's under it) and what they're called: set before they open. Or,
// recording (a folder), both screens as frames, laid out as a 3DS's (the
// touch panel under the stage, in the middle), ten a second, as PNGs: the
// windows then drawn hidden, their frames read back, so a recording needs
// nothing of the desktop's own screen
struct Windows {
  std::string title = "ScratchPadd";
  int left = 80, top = 60;
  std::string record;
};
void placeWindows(Windows windows);

// Nothing to set up on a desktop
class Graphics {};

// The stage's window, its size in points (the overlay's); and the renderer
// that draws it, whose frames a recording reads back
void openStage(std::optional<Scene::Display> &stage, int width, int height);
void watchStage(const Scene::Renderer &renderer);

// The keys down in whichever window has the keyboard (none: neither open)
std::optional<Input::Keyboard> keyboard();

// Both windows' events read; false once either is closed
bool keepRunning();

// A desktop's frames are always sent
inline void waitForTheRefresh() {}

// The touch panel's window: the picture it's given, drawn as it changes;
// the mouse held down in it is the stylus
class BottomScreen {
public:
  BottomScreen();
  ~BottomScreen();
  BottomScreen(const BottomScreen &) = delete;
  BottomScreen &operator=(const BottomScreen &) = delete;

  // A picture, `pixels` in rows of `width` (rows `fromRow` to before
  // `toRow` changed: -1, to the last)
  void present(int width, int height, const Scene::Colour *pixels, int fromRow = 0, int toRow = -1);
  // ...or `colourAt(i)` the colour of pixel i
  template <typename ColourAt>
  void present(int width, int height, ColourAt &&colourAt, int fromRow = 0, int toRow = -1) {
    std::vector<Scene::Colour> pixels(static_cast<std::size_t>(width) *
                                      static_cast<std::size_t>(height));
    for (std::size_t i = 0; i < pixels.size(); ++i)
      pixels[i] = colourAt(i);
    present(width, height, static_cast<const Scene::Colour *>(pixels.data()), fromRow, toRow);
  }

  // Where it's touched now: the mouse held down in its window, in the
  // picture's pixels (the pad's own touch when it isn't)
  Input::Touch touched(Input::Touch pads) const;

private:
  struct Window;
  std::unique_ptr<Window> window_;
};

} // namespace ScratchPadd::ConsoleScreens
