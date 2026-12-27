// ScreenPadd's touch panel and controls: the buttons and the stylus on
// every screen, your moves, and the touch panel's picture (a menu, a
// choosing screen, or the flat map with its buttons) put on the bottom
// screen
#include "ScreenPadd.hpp"

#include <CosmicHex/Handheld/BoardPick.hpp>
#include <CosmicHex/Handheld/DesktopKeys.hpp>
#include <CosmicHex/Handheld/MoveSpots.hpp>
#include <CosmicHex/Handheld/PassScreen.hpp>
#include <CosmicHex/Handheld/Platform.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <utility>

namespace CosmicHex::Handheld::App {

namespace {

// The scripted-taps builds (COSMIC_HEX_SCRIPTED_TAPS): taps the
// app makes itself at set seconds after starting, as if the stylus had, so
// a screen reached by touch can be seen in an emulator without touching it
// (and photographed for screenshot tests). Each: when, where on the touch
// panel (DS pixels, scaled to the 3DS's), held for a moment
struct ScriptedTap {
  double seconds;
  int x, y;
};
#ifdef COSMIC_HEX_SCRIPTED_TAPS
// Show resources opened, then closed again
constexpr std::array<ScriptedTap, 2> kScriptedTaps{{{12, 10, 10}, {18, 10, 10}}};
#else
constexpr std::array<ScriptedTap, 0> kScriptedTaps{};
#endif

// The self-playing build: how long it looks at the results before the next
// game
constexpr double kSecondsResultsWatched = 4;

} // namespace

// The buttons, by screen (ScreenFlow): the menus' (MenuScreens), any
// button once a game's won; in a game, watching: A pauses or goes on;
// playing, on your move: the touch panel's choosing screens, or up and
// down to choose from the list (the moves at the touched spot, or all of
// them), A to make it, B to show them all again
void ScreenPadd::handleButtons(const Input::Edges &pressed, bool zooming) {
  // Confirm and Back by the pad's own convention (Input's menu roles: on
  // a DS and 3DS, A and B)
  const Input::Button confirm = lastPad_.buttonFor(Input::Role::Confirm);
  const Input::Button back = lastPad_.buttonFor(Input::Role::Back);
  if (skipOrHurry(pressed, confirm, back))
    return;
  if (menus_.showing()) {
    if (menus_.press(pressed, confirm, back, now())) {
      shows_.answerTouch(); // (every button its tap)
      touchDirty_ = true;
    }
    return;
  }
  if (flow_.screen() == ScreenFlow::Screen::Won) {
    pressOnResults(pressed, confirm, back);
    return;
  }
  pressInGame(pressed, zooming, confirm, back);
}

// The results (ResultsScreen): A or B on to the title; left and right a
// hidden Charter, up and down the D-pad's focus on its Title button
void ScreenPadd::pressOnResults(const Input::Edges &pressed, Input::Button confirm,
                                Input::Button back) {
  for (const auto &[button, key] : padKeys<ResultsScreen::Key>(confirm, back))
    if (pressed.pressed(button)) {
      touchDirty_ = true;
      shows_.answerTouch();
      if (results_.press(key)) {
        apply(flow_.on(ScreenFlow::Event::Continue));
        return;
      }
    }
}

// An animation's end, or the start's next step, on Confirm or Back: true
// if the press was used
bool ScreenPadd::skipOrHurry(const Input::Edges &pressed, Input::Button confirm,
                             Input::Button back) {
  // (B: an animation straight to its end; pressed again, B's own job)
  if (pressed.pressed(back) && shows_.skippable()) {
    shows_.skip(true);
    return true;
  }
  // (A: on from the winner's celebration)
  if (shows_.celebrating() && pressed.pressed(confirm)) {
    shows_.answerTouch();
    shows_.skip(true);
    return true;
  }
  // (A: on from looking at the board, and from who goes first)
  if (shows_.lookingAtBoard() && pressed.pressed(confirm)) {
    shows_.answerTouch();
    shows_.startFirstRoll();
    return true;
  }
  if (shows_.firstRoll().on() && pressed.pressed(confirm)) {
    shows_.answerTouch();
    shows_.hurryFirstRoll(); // (the next die now; once all have landed, on)
    return true;
  }
  return false;
}

// In a game: the touch panel's buttons (BottomScreen::press: the D-pad
// moves, A picks then confirms, B goes back): a choosing screen's on your
// move, a screen to look at's (the other players, your cards) any time
void ScreenPadd::pressInGame(const Input::Edges &pressed, bool zooming, Input::Button confirm,
                             Input::Button back) {
  using Input::Button;
  using Key = BottomScreen::Key;
  // (A while the console's passed: taken, the game as they see it next)
  if (shows_.passing()) {
    if (pressed.pressed(confirm)) {
      shows_.answerTouch();
      shows_.takeConsole();
    }
    return;
  }
  // (A while a first-time tip shows: it's closed, and nothing else)
  if (pressed.pressed(confirm) && shows_.closeTip()) {
    shows_.answerTouch();
    touchDirty_ = true;
    return;
  }
  std::optional<Key> key;
  if (pressed.pressed(Button::Up))
    key = Key::Up;
  else if (pressed.pressed(Button::Down))
    key = Key::Down;
  else if (pressed.pressed(Button::Left) || (!zooming && pressed.pressed(Button::L)))
    key = Key::Left;
  else if (pressed.pressed(Button::Right) || (!zooming && pressed.pressed(Button::R)))
    key = Key::Right;
  else if (pressed.pressed(confirm))
    key = Key::Confirm;
  else if (pressed.pressed(back))
    key = Key::Back;
  if (key && bottomScreen_ && bottomScreen_->looking()) {
    shows_.answerPress(bottomScreen_->press(*key));
    touchDirty_ = true;
    return;
  }
  if (!shows_.playing()) {
    if (pressed.pressed(confirm)) {
      shows_.answerTouch();
      shows_.togglePaused();
    }
    return;
  }
  // A throws your dice when your roll waits (as Roll does), unless the
  // D-pad's pointer is on another button
  if (shows_.yourRollWaits() && pressed.pressed(confirm) &&
      (!bottomScreen_ || bottomScreen_->confirmRolls())) {
    shows_.answerTouch();
    shows_.askRoll();
    return;
  }
  // (the board's buttons work while your roll waits too, as touched)
  if (!shows_.latest() || (!shows_.latest()->yourMove && !shows_.yourRollWaits()))
    return;
  // (the trade screen still coming in: in place at once, as a tap does)
  if (key && tradeArriving()) {
    shows_.answerTouch();
    shows_.tradeScreenInPlace();
    touchDirty_ = true;
    return;
  }
  if (bottomScreen_ && key) {
    // (A on a place the pointer's on: it taps it, as a touch's does)
    if (*key == Key::Confirm && bottomScreen_->focusedPlace())
      tapPointer_ = true;
    const BottomScreen::Outcome outcome = bottomScreen_->press(*key);
    shows_.answerPress(outcome); // (as the scripted games answer it)
    if (shows_.use(outcome))
      selected_.reset();
    if (outcome.used) {
      touchDirty_ = true;
      return;
    }
  }
  pressMoveList(pressed, confirm, back);
}

// The list of moves' keys, only while it shows (debug builds)
void ScreenPadd::pressMoveList(const Input::Edges &pressed, Input::Button confirm,
                               Input::Button back) {
  using Input::Button;
  if (!bottomScreen_ || !bottomScreen_->showingMoveList())
    return;
  const std::vector<std::size_t> shown = movesShown();
  if (pressed.pressed(Button::Down) && cursor_ + 1 < shown.size())
    ++cursor_;
  if (pressed.pressed(Button::Up) && cursor_ > 0)
    --cursor_;
  if (pressed.pressed(back)) {
    selected_.reset();
    cursor_ = 0;
    touchDirty_ = true;
  }
  if (const auto &latest = shows_.latest();
      latest && pressed.pressed(confirm) && cursor_ < shown.size()) {
    shows_.play(latest->moves[shown[cursor_]]);
    selected_.reset();
    cursor_ = 0;
    touchDirty_ = true;
  }
}

// Whether your move is on a hex (the blockade's, after a 7), not a corner
bool ScreenPadd::choosingAHex() const {
  return shows_.latest() && shows_.latest()->yourMove &&
         shows_.latest()->state.phase == CosmicHex::Phase::Blockade;
}

// The moves listed on your move: those at the touched spot, or all of
// them (their places in the snapshot's list)
std::vector<std::size_t> ScreenPadd::movesShown() const {
  std::vector<std::size_t> shown;
  if (!shows_.latest())
    return shown;
  for (std::size_t i = 0; i < shows_.latest()->moves.size(); ++i)
    if (!selected_ || concerns(shows_.latest()->state, shows_.latest()->moves[i], *selected_))
      shown.push_back(i);
  return shown;
}

// A touch: on a menu, a tap as the stylus comes down; in a game, a tap
// selects the corner (and hex) under it, and a drag moves the board, when
// it's zoomed in
void ScreenPadd::handleTouch(const Input::Touch &touch) {
  const ScreenFlow::Screen screen = flow_.screen();
  if (screen != ScreenFlow::Screen::Game) {
    if (touch.down && !touchWasDown_) {
      if (screen == ScreenFlow::Screen::Won) {
        if (results_.touch(touch.x, touch.y)) // (a hidden Charter touched: chosen)
          apply(flow_.on(ScreenFlow::Event::Continue));
      } else
        menus_.tap(touch.x, touch.y, now());
      shows_.answerTouch(); // (every touch its tap, at once)
      touchDirty_ = true;
    }
    touchWasDown_ = touch.down;
    return;
  }
  if (touchUsed_) { // (till it's let go: pressUsed)
    touchUsed_ = touchWasDown_ = touch.down;
    return;
  }
  if (touch.down && !touchWasDown_) {
    touchStart_ = touchLast_ = {touch.x, touch.y};
    dragged_ = false;
  } else if (touch.down) {
    const int dx = touch.x - touchLast_[0], dy = touch.y - touchLast_[1];
    // (dragging moves the board only while the board is showing)
    if (std::abs(touch.x - touchStart_[0]) + std::abs(touch.y - touchStart_[1]) > 6 && onTheBoard())
      dragged_ = true;
    if (dragged_ && (dx != 0 || dy != 0) && picture_) {
      picture_->pan(static_cast<float>(dx), static_cast<float>(dy));
      touchDirty_ = true;
    }
    touchLast_ = {touch.x, touch.y};
  } else if (touchWasDown_ && !dragged_) {
    tapBoard();
  }
  touchWasDown_ = touch.down;
}

// A press that's done its work as it went down (GameShows::goOnFromRoll): what
// it's on does nothing as it's let go, a tap on the touch panel, a click on
// the board or a right click's Back
void ScreenPadd::pressUsed(const Input::Touch &touch) {
  shows_.answerTouch();
  touchUsed_ = touchWasDown_ = touch.down;
#ifdef COSMIC_HEX_DESKTOP
  boardPressedAt_.reset();
  rightDragged_ = true;
#endif
}

// A tap in a game, where the stylus came down: the touch panel's first
// (its buttons, its choosing screens, a place for what's being built);
// what it doesn't use selects a corner
void ScreenPadd::tapBoard() {
  tapBoardAt(touchStart_[0], touchStart_[1],
             picture_ ? picture_->at(touchStart_[0], touchStart_[1]) : std::nullopt);
}

// ...at (x, y) on the touch panel, `spot` the board's under it (the map's,
// or the 3D board's clicked: BoardPick)
void ScreenPadd::tapBoardAt(int x, int y, const std::optional<BoardPicture::Spot> &spot) {
  // (the console being passed: the tap takes it, and does nothing else)
  if (shows_.passing()) {
    shows_.answerTouch();
    shows_.takeConsole();
    touchDirty_ = true;
    return;
  }
  // (a first-time tip showing: the tap closes it, and does nothing else)
  if (shows_.closeTip()) {
    shows_.answerTouch();
    touchDirty_ = true;
    return;
  }
  // (the trade screen still coming in: in place at once, and the tap used
  // for nothing else, so nothing on it is touched unseen; its banner sweeps
  // on, the offer's words still to read: a B-style skip took it off in the
  // frame it came in)
  if (tradeArriving()) {
    shows_.answerTouch();
    shows_.tradeScreenInPlace();
    touchDirty_ = true;
    return;
  }
  const BottomScreen::Outcome outcome =
      bottomScreen_ ? bottomScreen_->tap(x, y, onTheBoard() ? spot : std::nullopt)
                    : BottomScreen::Outcome{};
  shows_.answerTouch(outcome); // (a tap, or "no": as the scripted games answer it)
  if (shows_.use(outcome)) {
    selected_.reset();
  } else if (!outcome.used) {
    // (the same place again: the pointer put away; elsewhere: it goes
    // there and taps it)
    const bool same = selected_ && spot && selected_->corner == spot->corner;
    selected_ = same ? std::nullopt : spot;
    tapPointer_ = selected_.has_value();
    if (same && bottomScreen_)
      bottomScreen_->putPointerAway();
  } else if (bottomScreen_ && bottomScreen_->chosenPlacement()) {
    tapPointer_ = true; // (a marked place chosen: the pointer taps it)
  }
  cursor_ = 0;
  touchDirty_ = true;
}

// The stylus as the scripted-taps builds have it: each tap down for a few
// frames at its time (else the stylus as it is)
Input::Touch ScreenPadd::scripted(const Input::Touch &touch) {
  const double now = std::chrono::duration<double>(Clock::now() - startedAt_).count();
  for (const ScriptedTap &tap : kScriptedTaps)
    if (now >= tap.seconds && now < tap.seconds + 0.1) {
      Input::Touch down = touch;
      down.down = true;
      down.x = static_cast<std::int16_t>(static_cast<float>(tap.x) * kTouchScale);
      down.y = static_cast<std::int16_t>(static_cast<float>(tap.y) * kTouchScale);
      return down;
    }
  return touch;
}

// The self-playing build (kScriptedPlay): the scripted player's next tap or
// button, as the stylus and pad would give it (a tap down for a few
// frames, then up; a button down for one), every half second on your move
// once what's over the board has played; and a new game after each win
// The buttons pressed and the taps made by the script or from outside
// (TapScreen, PressButton), with the pad's own: the presses so far
// counted with the pad's, so each frame's are the difference from the last
// as ever, and a tap held down a few frames
void ScreenPadd::addDriven(Input::Gamepad &pad) {
  for (std::size_t b = 0; b < scriptedPresses_.size(); ++b) {
    pad.presses[b] = static_cast<std::uint16_t>(pad.presses[b] + scriptedPresses_[b]);
    pad.releases[b] = static_cast<std::uint16_t>(pad.releases[b] + scriptedPresses_[b]);
  }
  if (scriptedTouchFrames_ > 0) {
    --scriptedTouchFrames_;
    pad.touch = scriptedTouch_;
  }
}

// A desktop's commands (DesktopKeys): a key as it goes down, and the right
// button as it's let go (Back), each pressing the game's own buttons
// through this frame's driven presses and taps (addDriven); whether any key
// or mouse button went down. A console's program has none of it
bool ScreenPadd::followDesktop(const std::optional<Input::Keyboard> &keys) {
#ifdef COSMIC_HEX_DESKTOP
  bool wentDown = false;
  if (keys) {
    for (const auto &[key, command] : DesktopKeys::kKeys)
      if (keys->isDown(key) && !lastKeys_.isDown(key))
        drive(command);
    for (std::size_t i = 0; i < keys->down.size(); ++i)
      wentDown = wentDown || (keys->down[i] & ~lastKeys_.down[i]) != 0;
    lastKeys_ = *keys;
  }
  const ConsoleScreens::Pointer pointer = ConsoleScreens::pointer().value_or(lastPointer_);
  wentDown =
      wentDown || (pointer.left && !lastPointer_.left) || (pointer.right && !lastPointer_.right);
  followBoardMouse(pointer);
  lastPointer_ = pointer;
  return wentDown;
#else
  (void)keys;
  return false;
#endif
}

#ifdef COSMIC_HEX_DESKTOP

// The mouse on the 3D board (BoardPick): the spot under it, for what's
// said of its hex and its ring; a click there (let go where it was pressed)
// a touch on that spot, as the map's would be
void ScreenPadd::followBoardMouse(const ConsoleScreens::Pointer &pointer) {
  hovered_.reset();
  std::optional<BoardPicture::Spot> spot;
  if (pointer.onStage && boardCamera_)
    if (const auto point =
            BoardPick::onBoard(*boardCamera_, static_cast<float>(stage_.width),
                               static_cast<float>(stage_.height), pointer.x, pointer.y))
      spot = BoardPick::spotAt(*point);
  if (spot)
    hovered_ = spot->hex;
  followBoardView(pointer);
  if (pointer.left && !lastPointer_.left) {
    boardPressedAt_ = {pointer.x, pointer.y};
  } else if (!pointer.left && lastPointer_.left && boardPressedAt_) {
    // (a click, not a drag: let go within a few of the stage's pixels)
    const bool still =
        std::abs(pointer.x - (*boardPressedAt_)[0]) + std::abs(pointer.y - (*boardPressedAt_)[1]) <=
        6;
    boardPressedAt_.reset();
    if (still && spot && flow_.screen() == ScreenFlow::Screen::Game && shows_.latest())
      tapBoardAt(-1, -1, spot); // (no place on the touch panel: none of its buttons)
  }
}

// The player's own look at the board (ViewControl): the wheel zooms toward
// the point under the mouse, a right-drag orbits; a right click that
// didn't drag is Back
void ScreenPadd::followBoardView(const ConsoleScreens::Pointer &pointer) {
  const bool onTheBoard = flow_.screen() == ScreenFlow::Screen::Game && boardCamera_;
  const Scene::Camera game = follow_.camera(turn_, showsNow());
  if (onTheBoard && pointer.onStage && pointer.wheel != 0) {
    const auto under = BoardPick::onBoard(*boardCamera_, static_cast<float>(stage_.width),
                                          static_cast<float>(stage_.height), pointer.x, pointer.y);
    view_.zoom(game, pointer.wheel,
               under ? std::optional(Scene::Vector3{under->x, 0, under->y}) : std::nullopt);
  }
  if (pointer.right && !lastPointer_.right) {
    rightPressedAt_ = {pointer.x, pointer.y};
    rightDragged_ = false;
  } else if (pointer.right && rightPressedAt_) {
    // (a drag once it's gone a few of the stage's pixels: a third of a degree
    // a pixel, up raising the eye toward overhead)
    constexpr float kDegreesAPixel = 0.33f;
    if (std::abs(pointer.x - (*rightPressedAt_)[0]) + std::abs(pointer.y - (*rightPressedAt_)[1]) >
        6)
      rightDragged_ = true;
    if (rightDragged_ && onTheBoard)
      view_.orbit(game, (pointer.x - lastPointer_.x) * kDegreesAPixel,
                  (lastPointer_.y - pointer.y) * kDegreesAPixel);
  } else if (!pointer.right && lastPointer_.right) {
    if (!rightDragged_)
      drive(DesktopKeys::Command::Back);
    rightPressedAt_.reset();
  }
}

// What a command does now: a tap where the board's button is, or a
// button pressed, as the pad's own would be
void ScreenPadd::drive(DesktopKeys::Command command) {
  using DesktopKeys::PadPress;
  if (command == DesktopKeys::Command::HomeView) {
    view_.home();
    return;
  }
  const bool inAGame =
      flow_.screen() == ScreenFlow::Screen::Game && bottomScreen_ && shows_.latest();
  const DesktopKeys::Effect effect = DesktopKeys::effectOf(
      command, inAGame ? &*bottomScreen_ : nullptr, flow_.screen() == ScreenFlow::Screen::Paused);
  if (effect.tap && scriptedTouchFrames_ == 0) {
    scriptedTouch_ = {.down = true,
                      .x = static_cast<std::int16_t>((*effect.tap)[0]),
                      .y = static_cast<std::int16_t>((*effect.tap)[1])};
    scriptedTouchFrames_ = 3;
  }
  if (effect.press) {
    const Input::Button button =
        *effect.press == PadPress::Confirm ? lastPad_.buttonFor(Input::Role::Confirm)
        : *effect.press == PadPress::Back  ? lastPad_.buttonFor(Input::Role::Back)
        : *effect.press == PadPress::Start ? Input::Button::Start
                                           : Input::Button::Right;
    ++scriptedPresses_[static_cast<std::size_t>(button)];
  }
}
#endif // COSMIC_HEX_DESKTOP

void ScreenPadd::playScripted(Input::Gamepad &pad) {
  // (the results looked at a moment, the Charters turned over, first; the
  // self-playing build's next game, but a game between devices' players
  // leave it to whoever drives them)
  if (flow_.screen() == ScreenFlow::Screen::Won) {
    if (!results_.moving(now()) && now() > results_.openedAt() + kSecondsResultsWatched &&
        kScriptedPlay)
      apply(flow_.on(ScreenFlow::Event::Continue));
    return;
  }
  if (flow_.screen() == ScreenFlow::Screen::Title && kScriptedPlay) {
    apply(flow_.on(ScreenFlow::Event::Play));
    apply(flow_.on(ScreenFlow::Event::Start));
    return;
  }
  if (scriptedTouchFrames_ > 0 || pad.touch.down)
    return; // (a tap still held)
  const bool waiting = (shows_.showsPlaying() && !shows_.dealt().on()) || shows_.yourChoiceWaits();
  if (flow_.screen() != ScreenFlow::Screen::Game || !shows_.latest() || !bottomScreen_ ||
      !picture_ || waiting || now() < nextScripted_)
    return;
  const ScriptedInput input =
      scriptedPlayer_.next(*shows_.latest(), *bottomScreen_, *picture_, shows_.yourRollWaits());
  if (input.kind == ScriptedInput::Kind::None)
    return;
  nextScripted_ = now() + 0.5;
  if (input.kind == ScriptedInput::Kind::Tap) {
    scriptedTouch_.down = true;
    scriptedTouch_.x = static_cast<std::int16_t>(input.x);
    scriptedTouch_.y = static_cast<std::int16_t>(input.y);
    scriptedTouchFrames_ = 3;
    pad.touch = scriptedTouch_;
    return;
  }
  using Key = BottomScreen::Key;
  const Input::Button button = input.key == Key::Confirm ? pad.buttonFor(Input::Role::Confirm)
                               : input.key == Key::Back  ? pad.buttonFor(Input::Role::Back)
                               : input.key == Key::Up    ? Input::Button::Up
                               : input.key == Key::Down  ? Input::Button::Down
                               : input.key == Key::Left  ? Input::Button::Left
                                                         : Input::Button::Right;
  // (down and up again within the frame: one press)
  const auto b = static_cast<std::size_t>(button);
  ++scriptedPresses_[b];
  ++pad.presses[b];
  ++pad.releases[b];
}

// Whether the touch panel shows the board (rather than a choosing screen)
bool ScreenPadd::onTheBoard() const {
  return !bottomScreen_ || bottomScreen_->mode() == BottomScreen::Mode::Board ||
         bottomScreen_->mode() == BottomScreen::Mode::Placing;
}

// Whether the title's fade from black shows on the touch panel too
bool ScreenPadd::onAMenuScreen() const {
  const ScreenFlow::Screen screen = flow_.screen();
  return screen == ScreenFlow::Screen::Title || screen == ScreenFlow::Screen::Setup ||
         screen == ScreenFlow::Screen::People || screen == ScreenFlow::Screen::Settings ||
         screen == ScreenFlow::Screen::HowToPlay || screen == ScreenFlow::Screen::Together ||
         screen == ScreenFlow::Screen::Join || screen == ScreenFlow::Screen::Lobby;
}

#ifdef COSMIC_HEX_DESKTOP
// The screens docked beside the touch panel (a desktop's own layout:
// kDockPanels), each drawn again when what it shows has changed (its key);
// none on the menus before a game (the title, the setup: no other players or
// turns yet), until the next game
void ScreenPadd::drawDockedPanels() {
  if (!ConsoleScreens::docksPanels() || !bottomScreen_)
    return;
  const bool inAGame = !onAMenuScreen();
  for (std::size_t i = 0; i < kDockPanels.size(); ++i) {
    if (dockedCanvases_.size() <= i) {
      dockedCanvases_.emplace_back(kTouchWidth, kDockPanels[i].height);
      dockedKeys_.emplace_back();
    }
    const int panel = static_cast<int>(i) + 1;
    if (!inAGame) {
      if (dockedKeys_[i])
        ConsoleScreens::hidePanel(panel);
      dockedKeys_[i].reset(); // (drawn again once there's a game)
      continue;
    }
    std::vector<int> key = bottomScreen_->panelKey(kDockPanels[i].panel);
    if (dockedKeys_[i] == key)
      continue;
    dockedKeys_[i] = std::move(key);
    Canvas &canvas = dockedCanvases_[i];
    bottomScreen_->drawPanel(kDockPanels[i].panel, canvas);
    ConsoleScreens::presentPanel(panel, canvas.width(), canvas.height(), canvas.pixels().data());
  }
}
#endif // COSMIC_HEX_DESKTOP

// The touch panel, drawn again: its picture, then on to the screen
void ScreenPadd::drawTouchPanel() {
  touchDirty_ = false;
#ifdef COSMIC_HEX_DESKTOP
  drawDockedPanels();
#endif
  bool showingMap = false; // (the map, rather than a menu or a choosing screen)
  const auto drawn = drawTouchPicture(showingMap);
  if (!drawn)
    return;
  presentTouchPanel(*drawn, showingMap);
}

// The touch panel's picture: a menu, a choosing screen in the board's
// place, or the board with its buttons drawn straight onto it (no copy of
// the map); none before a game's first state
std::optional<std::span<const ScratchPadd::Canvas::Pixel>>
ScreenPadd::drawTouchPicture(bool &showingMap) {
  if (!touchCanvas_)
    return std::nullopt;
  Canvas &canvas = *touchCanvas_;
  if (menus_.showing())
    return menus_.draw(canvas, now());
  if (flow_.screen() == ScreenFlow::Screen::Won) {
    results_.draw(canvas, now());
    return canvas.pixels();
  }
  if (!shows_.latest() || !bottomScreen_ || !picture_)
    return std::nullopt;
  BottomScreen &bottom = *bottomScreen_;
  const BoardPicture &picture = *picture_;
  // (the console being passed: no one's cards, whom to pass it to)
  if (shows_.passing()) {
    const int to = shows_.passingTo();
    drawPassScreen(canvas, shows_.names()[to], Palette::player(to));
    return canvas.pixels();
  }
  if (bottom.coversBoard()) {
    bottom.draw(canvas);
    return canvas.pixels();
  }
  // (the map drawn when the game changes, not again each frame of the
  // fade)
  if (!fading_)
    drawMapWithButtons();
  showingMap = true;
  return picture.pixels();
}

// The map, its marks, and the buttons over it
void ScreenPadd::drawMapWithButtons() {
  // The touched corner (or the blockade's hex), and where what's
  // being built may go
  const auto &latest = shows_.latest();
  if (!latest || !bottomScreen_ || !picture_)
    return;
  const auto &snapshot = *latest;
  BottomScreen &bottom = *bottomScreen_;
  BoardPicture &picture = *picture_;
  BoardPicture::Marks marks;
  if (selected_ && choosingAHex())
    marks.hex = selected_->hex;
  // (the blockade: where it can go, thinly; the one chosen, thicker)
  marks.hexes = bottom.placingHexes();
  if (bottom.placingBlockade())
    if (const auto chosen = bottom.chosenPlacement())
      marks.hex = snapshot.state.planets[static_cast<std::size_t>(chosen->a)].hex;
  // (the pointer, flat and still, where the top screen's chevron is going:
  // its target now, not where it was last aimed, which lags a tap by a frame)
  marks.pointer = pointerCorner();
  flatPointer_ = marks.pointer;
  // (and at the start, what's been touched, shown as the piece)
  const std::optional<CosmicHex::Action> chosen = bottom.chosenPlacement();
  std::optional<CosmicHex::Corner> chosenAt;
  if (chosen)
    chosenAt = CosmicHex::boardCorners()[static_cast<std::size_t>(chosen->a)];
  for (const CosmicHex::Corner &corner : bottom.placingCorners())
    if (corner != chosenAt)
      marks.corners.push_back(corner);
  marks.fuelCorners = bottom.placingCornersWithFuel();
  if (chosen && chosenAt)
    marks.preview = BoardPicture::Marks::Preview{
        *chosenAt, snapshot.state.turn, chosen->kind == CosmicHex::Action::Kind::PlaceShip};
  // (the ships and the blockade facing the way the top screen's do)
  for (std::size_t i = 0; i < snapshot.state.ships.size(); ++i)
    marks.shipHeadings.push_back(shows_.motion().restingHeading(i));
  marks.blockadeHeading = shows_.motion().blockadeHeading();
  // The map under the buttons, where they were and are, drawn
  // again, so they're drawn over it once (the map's
  // draw changes only what's changed)
  for (const BoardPicture::Area &area : overBoardAreas_)
    picture.redrawNext(area);
  overBoardAreas_ = bottom.overBoardAreas();
  for (const BoardPicture::Area &area : overBoardAreas_)
    picture.redrawNext(area);
  {
    auto timing = profile_.time(kProfileMap);
    // Tiles turned over still face down on the map until the stage
    // has shown them, then each fades in (Discovery)
    marks.faceDown = shows_.discovery().waitingAfterCurrent();
    if (const auto revealing = shows_.discovery().revealing(showsNow()))
      marks.revealing =
          BoardPicture::Marks::Revealing{.hex = revealing->hex, .shown = revealing->shown};
    picture.draw(snapshot.state, marks);
  }
  auto timing = profile_.time(kProfileButtons);
  Canvas board = Canvas::over(picture.pixelsToDrawOver(), kTouchWidth, kTouchHeight);
  bottom.drawOverBoard(board);
}

// Whether the trade screen is coming in over the board (an offer to you
// arriving: TradeArrival), rather than shown as it is
bool ScreenPadd::tradeArriving() const {
  return !menus_.showing() && bottomScreen_ && bottomScreen_->mode() == BottomScreen::Mode::Trade &&
         shows_.tradeArrival().moving(shows_.gameNow());
}

// The trade screen coming down over the board (the board as the screen
// showed it, left there): nothing until the banner's words have settled,
// then the screen's bottom rows at the top, more of it each frame (a slide
// rather than a fade: it reads as coming from the banner above, stays
// sharp throughout, and is a plain copy of rows on a DS, where a fade
// mixes every pixel)
void ScreenPadd::presentTradeArriving(std::span<const ScratchPadd::Canvas::Pixel> trade) {
  touchDirty_ = true;      // (and again next frame, until it's in place)
  screenShowsMap_ = false; // (the map shown again in full once it's gone)
  const float down = shows_.tradeArrival().down(shows_.gameNow());
  const int rows = static_cast<int>(std::lround(down * static_cast<float>(kTouchHeight)));
  if (rows > 0 && touchScreen_)
    touchScreen_->present(kTouchWidth, kTouchHeight,
                          trade.data() + static_cast<std::size_t>(kTouchHeight - rows) *
                                             static_cast<std::size_t>(kTouchWidth),
                          0, rows);
}

// The touch panel's picture to the bottom screen (a column at a time on a
// 3DS, whose screen is turned on its side). Fading from the menu to the
// map as the board comes down: the setup menu's picture (not drawn again
// in a game) and the map, mixed as they go to the screen, in whole numbers
// (no floating point and no buffers of their own: the DS has neither the
// hardware nor the memory); or the title fading in from black
void ScreenPadd::presentTouchPanel(std::span<const ScratchPadd::Canvas::Pixel> drawn,
                                   bool showingMap) {
  if (!showingMap && tradeArriving()) {
    presentTradeArriving(drawn);
    return;
  }
  if (!touchScreen_)
    return;
  ConsoleScreens::BottomScreen &screen = *touchScreen_;
  const float down = descent();
  std::optional<std::span<const ScratchPadd::Canvas::Pixel>> from;
  int weight = 256; // (of the map, out of 256)
  if (fadeFromMenu_ && down < 1 && menus_.lastPicture().size() == drawn.size()) {
    from = menus_.lastPicture();
    weight = static_cast<int>(down * 256);
    touchDirty_ = true; // (and again next frame, until it's done)
  } else if (fadeFromMenu_ && down >= 1) {
    fadeFromMenu_ = false;
    touchDirty_ = true; // (once more: the map as the game is now)
  }
  fading_ = from.has_value();
  // The title fading in from black (the menu below it too)
  const bool fromBlack = !from.has_value() && onAMenuScreen() && titleFadedIn() < 1;
  if (fromBlack) {
    weight = static_cast<int>(titleFadedIn() * 256);
    touchDirty_ = true; // (and again next frame, until it's done)
  }
  const std::span<const ScratchPadd::Canvas::Pixel> pixels = drawn;
  auto copying = profile_.time(kProfileOut); // (the picture to the screen)
  // A pixel's colour on its way to the screen: the picture's, or mid-fade
  // the menu's moved `weight` / 256 of the way to it. (Plain arithmetic on
  // the bytes: as a lambda a pixel this took 120 ms a frame on the DS,
  // the copy alone 2 to 6)
  const ScratchPadd::Canvas::Pixel *to = pixels.data();
  const ScratchPadd::Canvas::Pixel *mixFrom = from ? from->data() : nullptr;
  // (the map shown again: only its rows that changed; else all of it)
  const bool mapAgain = showingMap && screenShowsMap_;
  screenShowsMap_ = showingMap && !mixFrom && !fromBlack;
  if (!mixFrom && !fromBlack) {
    if (!mapAgain) {
      screen.present(kTouchWidth, kTouchHeight, to); // (as it is: the quick copy)
      return;
    }
    int fromRow = kTouchHeight, toRow = 0;
    if (picture_)
      for (const BoardPicture::Area &area : picture_->changed()) {
        fromRow = std::min(fromRow, area.y);
        toRow = std::max(toRow, area.y + area.height);
      }
    if (fromRow < toRow)
      screen.present(kTouchWidth, kTouchHeight, to, fromRow, toRow);
    return;
  }
  const auto colourAt = [to, mixFrom, weight](std::size_t i) -> Scene::Colour {
    const Scene::Colour b = ScratchPadd::toColour(to[i]);
    if (!mixFrom) // (from black)
      return {static_cast<std::uint8_t>((b.r * weight) >> 8),
              static_cast<std::uint8_t>((b.g * weight) >> 8),
              static_cast<std::uint8_t>((b.b * weight) >> 8), 255};
    const Scene::Colour a = ScratchPadd::toColour(mixFrom[i]);
    return {static_cast<std::uint8_t>(a.r + (((b.r - a.r) * weight) >> 8)),
            static_cast<std::uint8_t>(a.g + (((b.g - a.g) * weight) >> 8)),
            static_cast<std::uint8_t>(a.b + (((b.b - a.b) * weight) >> 8)), 255};
  };
  screen.present(kTouchWidth, kTouchHeight, colourAt);
}

} // namespace CosmicHex::Handheld::App
