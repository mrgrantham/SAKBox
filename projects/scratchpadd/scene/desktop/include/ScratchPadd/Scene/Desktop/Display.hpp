// Display.hpp - a desktop's Display: a GLFW window, set up for the desktop
// backend the program was built with (OpenGL, Metal or Vulkan), and its
// keyboard and mouse. Open it on the main thread (macOS insists), in a main-thread padd,
// and draw into it with a Scene::Renderer.
#pragma once

#include <ScratchPadd/Input/Keyboard.hpp>
#include <ScratchPadd/Scene/Types.hpp>

#include <functional>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

struct GLFWwindow;

namespace ScratchPadd::Scene {

// The keys apps use; letters and digits by their character (keyFor('W'))
enum class Key : int {
  Space = ' ',
  Escape = 256,
  Enter,
  Tab,
  Left,
  Right,
  Up,
  Down,
};
constexpr Key keyFor(char letterOrDigit) {
  return static_cast<Key>(letterOrDigit >= 'a' && letterOrDigit <= 'z' ? letterOrDigit - 'a' + 'A'
                                                                       : letterOrDigit);
}

enum class MouseButton { Left, Right, Middle };

class Display {
public:
  // Opens a window `width` x `height` points. If it can't (no display, or
  // the backend can't draw in it: no OpenGL 3.3, no Metal device, no
  // Vulkan), isOpen() is false and error() says why. `visible` false opens it hidden, for
  // drawing offscreen: tests, which read its frames back with
  // Desktop::readPixel.
  Display(int width, int height, const std::string &title, bool visible = true);
  ~Display();
  Display(const Display &) = delete;
  Display &operator=(const Display &) = delete;

  // False once it's been closed (by the user, close(), or Escape if
  // closeOnEscape) or if it never opened
  bool isOpen() const;
  void close();
  const std::string &error() const { return error_; }

  // Reads the keyboard and mouse: call once a frame, before looking at them
  void pollEvents();
  bool keyDown(Key key) const;
  // Whether `key` went down since the last pollEvents (each press once)
  bool keyPressed(Key key) const;
  bool mouseDown(MouseButton button) const;
  // Whether `button` went down since the last pollEvents (a trackpad's tap
  // can go down and up between two polls, which mouseDown misses)
  bool mousePressed(MouseButton button) const;
  // How far the wheel (or a trackpad's two fingers) scrolled since the last
  // pollEvents, up and away positive, in its notches
  float scrolled() const { return scrolled_; }
  // Where the cursor is, in points from the top-left
  float cursorX() const;
  float cursorY() const;
  // The keys down and the cursor, as the input library takes them: the
  // window's padd publishes it (publishState(display.keyboard())), and
  // GamePadd lays it onto the pad. No keys while a panel has the keyboard.
  Input::Keyboard keyboard() const;
  // Whether keys and the mouse are for the app, not a panel on top (set by
  // debug_ui while ImGui wants them)
  bool keyboardForApp() const { return !keyboardTaken_; }
  bool mouseForApp() const { return !mouseTaken_; }
  void setTaken(bool keyboard, bool mouse) {
    keyboardTaken_ = keyboard;
    mouseTaken_ = mouse;
  }

  // Seconds since it opened
  double seconds() const;
  // Its size in points, and in pixels (twice as many on a Retina screen)
  int width() const;
  int height() const;
  int pixelWidth() const;
  int pixelHeight() const;

  bool visible() const { return visible_; }

  // Shows the frame drawn (Renderer::endFrame calls it): first runs each
  // drawing added with drawLast (debug_ui's panels), then has the backend
  // show it (OpenGL swaps buffers, waiting for the screen's refresh; Metal's
  // renderer presents it after)
  void present();
  // Adds a drawing for present() to run last; returns a number to stop it
  // with stopDrawingLast (before whatever it draws is gone)
  int drawLast(std::function<void()> draw) {
    drawLast_.push_back({++lastDrawingId_, std::move(draw)});
    return lastDrawingId_;
  }
  void stopDrawingLast(int id) {
    std::erase_if(drawLast_, [id](const auto &drawing) { return drawing.first == id; });
  }
  // Adds something to run after each frame its renderer finishes (the last
  // step of Renderer::endFrame: a hidden display's frame can be read back
  // by then, Desktop::readPixel), such as another window showing it
  // (console_screens' one window); returns a number to stop it with
  // stopAfterEachFrame
  int afterEachFrame(std::function<void()> run) {
    afterEachFrame_.push_back({++lastDrawingId_, std::move(run)});
    return lastDrawingId_;
  }
  void stopAfterEachFrame(int id) {
    std::erase_if(afterEachFrame_, [id](const auto &after) { return after.first == id; });
  }
  // Runs those (each backend's Renderer::endFrame calls it, last)
  void frameEnded() {
    for (const auto &[id, run] : afterEachFrame_)
      run();
  }

  // The GLFW window, for desktop libraries that need it (ImGui's backend);
  // null on the web, which has no GLFW window
  GLFWwindow *glfw() const;

  // What the backend keeps with the window (WindowBackend.hpp: OpenGL's
  // context state, Metal's layer, Vulkan's surface and swapchain), for the
  // backend only
  void *surface() const;
  void setSurface(std::shared_ptr<void> surface);

private:
  // What a display keeps with its window: the desktop's is a GLFW window, the
  // web's an emscripten context. Each Display.cpp fills in its own Impl, so
  // the platform-independent members below stay in the class
  struct Impl;
  std::unique_ptr<Impl> impl_;

  static void keyCallback(GLFWwindow *window, int key, int scancode, int action, int mods);
  static void mouseButtonCallback(GLFWwindow *window, int button, int action, int mods);
  static void scrollCallback(GLFWwindow *window, double x, double y);

  std::string error_;
  std::set<int> pressed_, pressing_; // since the last poll; arriving
  std::set<int> mousePressed_, mousePressing_;
  float scrolled_ = 0, scrolling_ = 0;
  std::vector<std::pair<int, std::function<void()>>> drawLast_, afterEachFrame_;
  int lastDrawingId_ = 0;
  bool keyboardTaken_ = false, mouseTaken_ = false;
  bool visible_ = true;
};

} // namespace ScratchPadd::Scene
