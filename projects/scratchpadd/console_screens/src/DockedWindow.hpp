// DockedWindow.hpp - a console app's own layout in a desktop window
// (Window::layout Desktop): the stage is the window itself, drawn at its
// own size, and the app's touch screen is a panel docked down its right
// edge (DockLayout.hpp), drawn into the stage's own frame before it ends: a
// texture on a quad filling a view at the panel's place, sampled
// nearest-neighbour at the UI size (Gregory, Game Engine Architecture
// 12.7.2; its line and the folded dock's tab are overlays, 12.8). The mouse
// on the panel is the stylus; elsewhere on the board it's the app's
// (ConsoleScreens::pointer). Inside console_screens only.
#pragma once

#include "WindowParts.hpp"

#include <ScratchPadd/ConsoleScreens/DockLayout.hpp>

#include <optional>

namespace ScratchPadd::ConsoleScreens {

class DockedWindow {
public:
  // A new window's size, in points: as placed, or newWindowSize(1) (one
  // opening at UI size 2 by its screen is made that size's once it's open)
  static Size newSize(const Window &placed);

  DockedWindow(const Window &placed, Scene::Display &stage);
  ~DockedWindow();
  DockedWindow(const DockedWindow &) = delete;
  DockedWindow &operator=(const DockedWindow &) = delete;

  // The stage's renderer, which draws the panels too
  void attach(Scene::Renderer &renderer);
  // The mouse, once a frame (after the stage's events are read): the
  // folded dock's tab, a touch on the panel, the board's pointer
  void follow();

  Input::Keyboard keyboard() const { return stage_.keyboard(); }
  std::optional<Point> touched() const { return touched_; }
  Pointer pointer() const { return pointer_; }
  // Where the app draws: the board, in the UI size's units
  StageArea area() const;

  // The touch screen's picture, rows `fromRow` to before `toRow` changed
  // (between the stage's frames)
  void touchPicture(int width, int height, const Scene::Colour *pixels, int fromRow, int toRow);
  // A further panel's picture (panel 1 on: the touch screen is 0), between
  // the stage's frames
  void panelPicture(int panel, int width, int height, const Scene::Colour *pixels);
  // ...left out of the dock until its next picture (ConsoleScreens::hidePanel)
  void panelHidden(int panel);
  // The touch screen over the board's middle, or back in the dock
  // (ConsoleScreens::touchOverStage)
  void touchOverBoard(bool over) { overBoard_ = over; }
  // The dock drawn into the stage's frame, before it ends
  void drawDock(Scene::Renderer &renderer);
  // After each of the stage's frames: a recording's, when one's due
  void frameEnded();

private:
  void layOutAgain();
  void remember() const;
  DockPlan plan() const;

  Window placed_;
  int uiSize_ = 1; // (placed_'s, or chosen by the screen: Window::uiSize)
  Scene::Display &stage_;
  Scene::Renderer *renderer_ = nullptr;
  ScreenPicture touch_;
  std::vector<ScreenPicture> more_; // (panels 1 on)
  Scene::Mesh backdrop_;            // (behind the dock's panels)
  bool open_ = false;               // (a folded dock's panels shown)
  bool overBoard_ = false;          // (the touch screen over the board: touchOverBoard)
  DockLayout layout_;
  enum class Held { Nothing, Touching, Board, Other };
  Held held_ = Held::Nothing;
  std::optional<Point> touched_;
  Pointer pointer_;
  GLFWcursor *pointing_ = nullptr;
  bool pointingShown_ = false;
  Scene::Desktop::FramePixels frame_;
  int frames_ = 0;
  Clock::time_point nextFrame_{};
};

} // namespace ScratchPadd::ConsoleScreens
