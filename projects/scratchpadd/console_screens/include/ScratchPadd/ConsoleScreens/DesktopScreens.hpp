// DesktopScreens.hpp - a console's two screens on a desktop, in one
// window, through the same calls the consoles make (ConsoleScreens.hpp
// includes this off a console). The app keeps its two screens as they are:
// the stage (the top screen) a scene Display of its size, drawn hidden and
// read back, and the touch screen a picture it's given. The window shows
// both, one big and the other small beside it (like a minimap), or the two
// side by side, their pixels scaled by whole numbers (ScreenLayout.hpp).
// The mouse on the touch screen is the stylus; the keyboard is laid onto
// the pad (GamePadd). An app made for the consoles runs on a Mac with
// nothing of its own changed but where it opens its stage; Cosmic Hex's
// desktop app does.
//
// Which screen is big changes only when the person asks:
//   the swap button, or X   swaps them
//   a click on the small touch screen   makes it the big one, to touch it
//   V   both side by side, at the same scale, or back to big and small
//   C   hides the small screen (the big one takes its room), or shows it
// (X, V and C aren't passed on to the app: none of its keys)
// The window can remember all that between runs, with its size and place
// (Window::remember: a few lines of words in the app's files folder,
// RememberedWindow.hpp).
//
//   Window window = ConsoleScreens::remembered({.title = "Cosmic Hex", .remember = "window.txt"});
//   ... (the command line over what's remembered)
//   ConsoleScreens::placeWindow(window);
//   ConsoleScreens::openStage(stage, 400, 240);   // (on the main thread)
//   BottomScreen bottom;                          // the touch screen
#pragma once

#include <ScratchPadd/ConsoleScreens/RememberedWindow.hpp>
#include <ScratchPadd/ConsoleScreens/ScreenLayout.hpp>
#include <ScratchPadd/Input/Gamepad.hpp>
#include <ScratchPadd/Input/Keyboard.hpp>
#include <ScratchPadd/Scene/Desktop/Display.hpp>
#include <ScratchPadd/Scene/Scene.hpp>
#include <ScratchPadd/Scene/Types.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace ScratchPadd::ConsoleScreens {

// What a recording's frames show: the window as it shows the screens, or
// the two stacked as a 3DS has them (the top screen over the touch screen,
// each console pixel two of the frame's), however the window shows them
enum class Recorded { AsShown, Stacked };

// Where the window goes on the desktop (its top left), how big it is (in
// points; 0: as the screens need, the main one at twice its size), what
// it's called and how the screens are shown at first. `remember`: a file
// in the app's files folder (Storage::Folders) that keeps how the screens
// were shown and the window's size and place when it closes, for the next
// run to open as it was (remembered(), below; none: nothing kept). Or,
// recording (a folder), the window drawn hidden and its frames written
// there, ten a second, as PNGs (as shown: at the window's size in points,
// half a Retina screen's pixels across, for smaller files), so a recording
// needs nothing of the desktop's own screen; a recording keeps nothing.
// Set before the stage opens
struct Window {
  std::string title = "ScratchPadd";
  int left = 80, top = 60;
  int width = 0, height = 0;
  ScreenChoice screens;
  std::string remember;
  std::string record;
  Recorded recordAs = Recorded::AsShown;
};
void placeWindow(Window window);

// `window` with what its `remember` file kept (as it was where that says
// nothing, or there's no file): the app's own settings over it after, such
// as its command line's
Window remembered(Window window);

// Nothing to set up on a desktop
class Graphics {};

// The stage, `width` x `height`: a hidden Display, its frames shown in the
// window (which opens with it); and the renderer that draws it, whose
// frames the window reads back
void openStage(std::optional<Scene::Display> &stage, int width, int height);
void watchStage(const Scene::Renderer &renderer);

// The keys down in the window (none: it isn't open)
std::optional<Input::Keyboard> keyboard();

// The mouse, for the app beside the stylus (none: no window): whether it's
// over the stage and where, in the stage's own pixels, and its buttons
// (the left one is the stylus over the touch screen)
struct Pointer {
  bool onStage = false;
  float x = 0, y = 0;
  bool left = false, right = false;
};
std::optional<Pointer> pointer();

// The window's events read (the keys above, the mouse); false once it's
// closed
bool keepRunning();

// A desktop's frames are always sent
inline void waitForTheRefresh() {}

// The touch screen: the picture it's given, shown in the window as it
// changes; the mouse held down on it, the stylus. The window closes with
// it (the app made it just after the stage, and lets it go first)
class BottomScreen {
public:
  BottomScreen() = default;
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

  // Where it's touched now: the mouse held down on it in the window, in
  // the picture's pixels (the pad's own touch when it isn't)
  Input::Touch touched(Input::Touch pads) const;
};

} // namespace ScratchPadd::ConsoleScreens
