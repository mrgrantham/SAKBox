// ScreenPadd.hpp - the screens, on the main thread: the stage (the 3D
// scene: the title, the setup's board, the game's board with the shows
// over it) and the touch panel (the menus, the flat map and its buttons),
// the pad and the stylus, and the game's flow from the title to a win.
// TablePadd plays the game; each new state comes as a TableSnapshot.
//
// Its members are defined by role (ScreenLayout.hpp says where each role
// draws):
//
//   ScreenPadd.cpp      starting, the frame loop, holds, the animations' pace
//   GameFlow.cpp        a snapshot's arrival, starting and stopping games,
//                       who goes first, the dice, the win
//   BoardDrawing.cpp    the stage's scenes: the title, the setup's board,
//                       the game's board and its pieces
//   ShowsOverBoard.cpp  what shows over the board: the HUD, banners,
//                       close-ups, the shows' updates, the pointer
//   TouchPanel.cpp      the touch panel's picture, the buttons and touch,
//                       your moves
//
// and the menus are their own class (MenuScreens).
#pragma once

#if defined(__NDS__)
#include <ScratchPadd/Scene/DS/Display.hpp>
#elif defined(__3DS__)
#include <ScratchPadd/Scene/3DS/Display.hpp>
#else
#include <ScratchPadd/Scene/Desktop/Display.hpp> // (the consoles' app on a desktop)
#endif

#include "AppBasics.hpp"
#include "MemoryReadout.hpp"
#include "MenuScreens.hpp"
#include "ScreenLayout.hpp"
#include <CosmicHex/Handheld/Platform.hpp>
#include <CosmicHex/Handheld/TableMessages.hpp>
#ifdef COSMIC_HEX_TABLE_EFFECTS
#include <CosmicHex/Handheld/TableEffects.hpp>
#endif
#ifdef COSMIC_HEX_EFFECTS_METER
#include <CosmicHex/Handheld/FrameMeter.hpp>
#endif
#ifdef COSMIC_HEX_DESKTOP
#include <CosmicHex/Handheld/SharpFaces.hpp>
#endif

#include <CosmicHex/Art.hpp>
#include <CosmicHex/Handheld/BoardMotion.hpp>
#include <CosmicHex/Handheld/BoardPicture.hpp>
#include <CosmicHex/Handheld/BoardView.hpp>
#include <CosmicHex/Handheld/BottomScreen.hpp>
#include <CosmicHex/Handheld/DesktopKeys.hpp>
#include <CosmicHex/Handheld/GamePictures.hpp>
#include <CosmicHex/Handheld/GameShows.hpp>
#include <CosmicHex/Handheld/GameSounds.hpp>
#include <CosmicHex/Handheld/Hud.hpp>
#include <CosmicHex/Handheld/Pickers.hpp>
#include <CosmicHex/Handheld/PlayerNames.hpp>
#include <CosmicHex/Handheld/ResultsScreen.hpp>
#include <CosmicHex/Handheld/RollDice.hpp>
#include <CosmicHex/Handheld/ScorePops.hpp>
#include <CosmicHex/Handheld/ScreenFlow.hpp>
#include <CosmicHex/Handheld/ScriptedPlayer.hpp>
#include <CosmicHex/Handheld/TopShows.hpp>
#include <CosmicHex/Handheld/TopViews.hpp>
#include <CosmicHex/Handheld/WinCelebration.hpp>
#include <ScratchPadd/Banner/Banner.hpp>
#include <ScratchPadd/Canvas/Canvas.hpp>
#include <ScratchPadd/ConsoleScreens/ConsoleScreens.hpp>
#include <ScratchPadd/FrameProfile.hpp>
#include <ScratchPadd/Input/GamePadd.hpp>
#include <ScratchPadd/PictureSlot/PictureSlot.hpp>
#include <ScratchPadd/Scene/Scene.hpp>
#include <ScratchPadd/ScratchPadd.hpp>
#include <ScratchPadd/StillFrames/StillFrames.hpp>
#include <ScratchPadd/TitleScene/TitleScene.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace CosmicHex::Handheld::App {

namespace Input = ScratchPadd::Input;
namespace ConsoleScreens = ScratchPadd::ConsoleScreens;

// The renderer, made as the app starts: always there while the stage is
// drawn (none is a bug, stopped at once rather than drawn through)
inline Scene::Renderer &made(std::optional<Scene::Renderer> &renderer) {
  if (!renderer)
    std::abort();
  return *renderer;
}

class ScreenPadd : public ScratchPadd::Base {
public:
  explicit ScreenPadd(ScratchPadd::System *system);
  std::string name() override { return "ScreenPadd"; }
  ScratchPadd::ControlValueMap generateControls() override { return {}; }
  ScratchPadd::Runs runs() override { return ScratchPadd::Runs::OnMainThread; }
  // Finds AudioPadd and gives it the game's sounds
  void prepare() override;
  void starting() override;

private:
  // Where each frame's time goes (the DS's stutter), shown on
  // the -watch builds: the touch panel, the dice, the stage (its
  // wait for the refresh included), and that wait
  // (and, the board's pieces, the renderer's own CPU time and
  // its overlay's, from Scene::FrameTimes, and of the touch panel, the
  // map and the buttons over it)
  static constexpr std::size_t kProfileBottom = 0, kProfileOut = 1, kProfileDice = 2,
                               kProfileTop = 3, kProfileWait = 4, kProfilePieces = 5,
                               kProfileRenderer = 6, kProfileOverlay = 7, kProfileMap = 8,
                               kProfileButtons = 9;
  // The gaps' meshes for the last two boards drawn: while the setup's
  // boards slide, both show at once (the user's: the old one's
  // outlines went missing during the slide), each with the tiles it's for
  struct BoardGaps {
    std::vector<CosmicHex::Hex> tiles;
    Scene::Mesh mesh;
  };
  static constexpr Scene::Colour kFuelOrange{235, 150, 80}; // (fuel's, as its card's band)

  // ScreenPadd.cpp: starting, the frame loop, holds, the animations' pace
  void loadPieces();
  void frame();
  void zoomMap(const Input::Edges &pressed, bool zooming);
  void followTouchPanel();
  void updateShows();
  void prepareMap();
  void save(const char *file, std::string_view bytes);
  // The settings as the menus have them: the shows' pace, the sounds' level
  void applySettings();
  void playMusic();
  // The app's real clock, in seconds (menus, buttons)
  double now() const { return secondsSince(startedAt_); }
  // The shows' clock and the game's (GameShows)
  double showsNow() const { return shows_.showsNow(); }
  double gameNow() const { return shows_.gameNow(); }

  // GameFlow.cpp: a snapshot's arrival, starting and stopping games, the
  // shows' hooks, the win
  void onSnapshot(const TableSnapshot &snapshot);
  void hookShows();
  void apply(const ScreenFlow::Step &step);
  void startGame();
  void startNetworkedGame();
  void celebrate(const State &state);
  void updateCelebration();
  void showResults();

  // BoardDrawing.cpp: the stage's scenes
  void drawStage();
  void beginStage(const Scene::Camera &camera, const Scene::Environment &environment);
  void endStage();
  float stageAspect() const;
  void drawTitle();
  float titleFadedIn() const;
  static Scene::Environment boardEnvironment(float flat = 0);
  float descent() const;
  void drawBoard(const State *shown);
  void drawSetup();
  void drawGaps(const State &state, const Scene::Transform &placement);
  Scene::Mesh gapsFor(const State &state);
  void drawShip(const ShipPose &pose, const Scene::Transform &placement, Scene::Colour colour,
                std::uint8_t alpha = 31);
  void drawPieces(const State &state, const Scene::Transform &placement);
  void drawTile(CosmicHex::Hex hex, std::optional<float> turn, CosmicHex::Art::Face down,
                CosmicHex::Art::Face up, const Scene::Transform &placement);
  void drawTiles(const State &state, const Scene::Transform &placement, float t);
  void drawStations(const State &state, const Scene::Transform &placement, float t);
  void drawShips(const State &state, const Scene::Transform &placement, float t);
  void drawSelectedShip();
#ifdef COSMIC_HEX_TABLE_EFFECTS
  // The board's effects (TableEffects): whether they're on (not with
  // Animations Off), and each frame's: the effects moved on, the shadows
  // and the dust
  bool effectsOn() const;
  void updateTableEffects(const Scene::Camera &camera);
  void drawShadow(const Scene::Vector3 &foot, float radius);
  void drawShadows(const State &state, const Scene::Transform &placement, float t);
  void drawDust(const Scene::Camera &camera);
#endif
#ifdef COSMIC_HEX_DESKTOP
  // ...and a desktop's: whether the dice roll on the table (the app's own
  // layout), and the dice drawn there
  bool diceOnTable() const;
  void drawDiceOnTable(const TopFrame &frame);
  // ...the table laid for dice about to be thrown, and the pieces standing
  // where they'll roll (GameShows::Hooks::diceObstacles); who goes first's
  // dice's shadows
  std::vector<Dice::Obstacle> diceObstacles(GameShows::Thrown thrown);
  void drawFirstRollShadows();
  // ...and the tile faces drawn at the size the board shows them: the
  // consoles' drawings, only sharper (SharpFaces)
  void sharpenFaces(const Scene::Camera &camera);
#endif
#ifdef COSMIC_HEX_EFFECTS_METER
  // The measuring build's readout (FrameMeter)
  void drawEffectsMeter(Scene::Overlay &overlay);
#endif

  // ShowsOverBoard.cpp: what shows over the board for a while
  void drawShowsOverBoard(const TopFrame &frame);
  bool bannerOverShow() const;
  // Whether the results are over the board's middle, the board dimmed behind
  // them (a desktop's own layout, once a game's won: ConsoleScreens::
  // touchOverStage), rather than on the touch panel under the title scene
  bool resultsOverBoard() const {
    return flow_.screen() == ScreenFlow::Screen::Won && ConsoleScreens::docksPanels();
  }
  void drawText(const TopFrame &frame);
  void drawHudLayer(const TopFrame &frame);
  std::optional<HudTurnLine> turnLineLook() const;
  void drawWatchReadouts(Scene::Overlay &overlay);
  void drawHeldTag(Scene::Overlay &overlay);
  int infoPlayer(const State &state) const;
  // Who won, in words (PlayerNames::winLine: you, or the bots; a shared win)
  std::string winLine(const State &state) const;
  void drawBanner(Scene::Overlay &overlay);
  void drawBand(Scene::Overlay &overlay, const ScratchPadd::Banner::Look &look,
                std::optional<float> top = std::nullopt);
  void drawMoves(Scene::Overlay &overlay);
  void showProfile();
  bool closeUpTile(CosmicHex::Art::Face face);
  bool closeUpTileInto(ScratchPadd::PictureSlot &slot, CosmicHex::Art::Face face, int size);
  void updatePointer();
  std::optional<CosmicHex::Corner> pointerCorner() const;
  bool topMoving() const;
  bool topIsStill() const;

  // TouchPanel.cpp: the touch panel's picture, the buttons and touch, your
  // moves
  void handleButtons(const Input::Edges &pressed, bool zooming = false);
  bool skipOrHurry(const Input::Edges &pressed, Input::Button confirm, Input::Button back);
  void pressInGame(const Input::Edges &pressed, bool zooming, Input::Button confirm,
                   Input::Button back);
  void pressMoveList(const Input::Edges &pressed, Input::Button confirm, Input::Button back);
  void pressOnResults(const Input::Edges &pressed, Input::Button confirm, Input::Button back);
  bool choosingAHex() const;
  std::vector<std::size_t> movesShown() const;
  void handleTouch(const Input::Touch &touch);
  void pressUsed(const Input::Touch &touch);
  void tapBoard();
  void tapBoardAt(int x, int y, const std::optional<BoardPicture::Spot> &spot);
  void followBoardMouse(const ConsoleScreens::Pointer &pointer);
  void followBoardView(const ConsoleScreens::Pointer &pointer);
  void drawHover(Scene::Overlay &overlay);
  Input::Touch scripted(const Input::Touch &touch);
  void addDriven(Input::Gamepad &pad);
  // (true: a key or a mouse button went down)
  bool followDesktop(const std::optional<Input::Keyboard> &keys);
  void drive(DesktopKeys::Command command);
  void driveFromOutside();
  void askTable(const TableAsk &ask);
  void playScripted(Input::Gamepad &pad);
  bool onTheBoard() const;
  bool onAMenuScreen() const;
  void drawTouchPanel();
  void drawDockedPanels();
  std::optional<std::span<const ScratchPadd::Canvas::Pixel>> drawTouchPicture(bool &showingMap);
  void drawMapWithButtons();
  void presentTouchPanel(std::span<const ScratchPadd::Canvas::Pixel> drawn, bool showingMap);
  bool tradeArriving() const;
  void presentTradeArriving(std::span<const ScratchPadd::Canvas::Pixel> trade);

  // The stage: its display and renderer, and what it draws with
  std::optional<Scene::Display> display_;
  // ...where it draws this frame and its size there (a console's screen,
  // or a desktop window's board, resized), read each frame
  ConsoleScreens::StageArea stage_{.width = kStageWidth, .height = kStageHeight};
  // ...and the layout it's in, chosen once as it opens (TopViews' StageLayout)
  StageLayout stageLayout_ = StageLayout::Console;
  std::optional<Scene::Renderer> renderer_;
  Scene::Mesh station_, colony_, ship_, flame_, stars_, hexRing_, cornerRing_, chevron_;
  // The pictures the board and the views over it draw with (TopViews)
  TopPictures pictures_;
  // Close-ups: the slots pictures shown big are drawn into (GamePictures)
  CloseUpSlots closeUps_;
  // The title scene
  std::optional<ScratchPadd::TitleScene::TitleScene> title_;
  Clock::time_point titleStarted_;

  // Measured, for the -watch builds: memory, and each frame's time
  MemoryReadout memory_;
  ScratchPadd::FrameProfile profile_{"btm", "out", "dice", "top", "wait",
                                     "pcs", "3d",  "ovl",  "map", "btn"};
  std::string profileLine_;
  double startSeconds_ = 0; // (the start's work: starting())

  // The game as last sent, how it's shown moving, and the shows over the
  // board (GameShows: their state, timing and holds; drawn here)
  GameShows shows_{static_cast<float>(kStageWidth)};
  // What the game sounds like (GameSounds: the shows' moments and the
  // touches'), played by AudioPadd
  GameSounds sounds_{static_cast<std::uint64_t>(Clock::now().time_since_epoch().count())};
  ScratchPadd::PaddAddress audio_;
  float turn_ = 0;
  Scene::Mesh die_; // (the roll's dice)
#ifdef COSMIC_HEX_TABLE_EFFECTS
  // The board's effects: the dust, and the soft disc the shadows and the
  // dust's motes are drawn with; how many of each the last frame drew (for
  // the measuring build's readout)
  TableEffects tableEffects_;
  Scene::Mesh softDisc_;
  int shadowsDrawn_ = 0, motesDrawn_ = 0;
#endif
#ifdef COSMIC_HEX_DESKTOP
  // ...and the table the dice were thrown onto, laid there as the camera
  // looked when they were thrown
  std::optional<Scene::Transform> diceTable_;
  double diceThrownAt_ = -1;
  bool diceTableLaid_ = false; // (by diceObstacles, as they were thrown)
  // ...and the tile faces at the window's size: how big, and those drawn
  FaceSharpness faceSharpness_;
  std::unique_ptr<SharpFaces<Scene::Texture>> sharpFaces_;
#endif
#ifdef COSMIC_HEX_EFFECTS_METER
  // The measuring build's: what the board's frames cost, and whether
  // SELECT has turned the effects off to compare
  FrameMeter effectsMeter_;
  bool effectsHeldOff_ = false;
#endif

  // The self-playing build's player (kScriptedPlay): its next input's
  // time, and a tap held down for a few frames
  ScriptedPlayer scriptedPlayer_{
      static_cast<std::uint64_t>(Clock::now().time_since_epoch().count()), kScriptedButtons};
  double nextScripted_ = 0;
  int scriptedTouchFrames_ = 0;
  bool playByScript_ = kScriptedPlay; // (the scripted player: the build's, or asked: PlayByScript)
  Input::Touch scriptedTouch_{};
  std::array<std::uint16_t, Input::kButtons> scriptedPresses_{};

  // The pad and the clock
  Input::Gamepad lastPad_;
  // A desktop's keys and mouse as last read (DesktopKeys: its commands)
  Input::Keyboard lastKeys_;
  ConsoleScreens::Pointer lastPointer_;
  // The 3D board as last drawn in a game (its camera: none on the title or
  // the setup's), the hex under the mouse, and where a press on it began
  std::optional<Scene::Camera> boardCamera_;
  std::optional<CosmicHex::Hex> hovered_;
  std::optional<std::array<float, 2>> boardPressedAt_;
  // ...and the player's own look at it (the wheel, a right-drag, Home), and
  // where a right press began and whether it's dragged since
  ViewControl view_;
  std::optional<std::array<float, 2>> rightPressedAt_;
  bool rightDragged_ = false;
  Clock::time_point startedAt_ = Clock::now(); // (the scripted taps' times)

  // The touch panel: the flat board (BoardPicture), its buttons and
  // choosing screens (BottomScreen), written straight into the bottom
  // screen's one framebuffer when it changes
  std::optional<ConsoleScreens::BottomScreen> touchScreen_;
  std::optional<BoardPicture> picture_;
  std::optional<BottomScreen> bottomScreen_;
  std::optional<Canvas> touchCanvas_;
  // ...and the screens docked beside it on a desktop (kDockPanels), with
  // what each last showed (BottomScreen::panelKey; none before it's drawn)
  std::vector<Canvas> dockedCanvases_;
  std::vector<std::optional<std::vector<int>>> dockedKeys_;
  std::optional<Clock::time_point> feedbackSince_;
  bool pressDrawn_ = false; // (a button's press glow drawn last frame)
  bool touchDirty_ = true, touchWasDown_ = false, dragged_ = false;
  bool touchUsed_ = false; // (the touch down has done its work: pressUsed)
  std::array<int, 2> touchStart_{}, touchLast_{};
  // What's selected on the board (touched), and the list of moves' cursor
  std::optional<BoardPicture::Spot> selected_;
  bool tapPointer_ = false;                      // (a touch chose a corner: the pointer taps it)
  std::optional<CosmicHex::Corner> flatPointer_; // (where the map last drew the pointer)
  CameraFollow follow_;                          // (the game's camera, following the corner chosen)
  std::optional<CosmicHex::Corner> followedCorner() const;
  // The PAUSED banner's coming and going (an info view holding the game):
  // since when it's been held, or let go
  double heldChangedAt_ = -1e9;
  bool heldShown_ = false;
  // How far Show resources' cards are in this frame (drawResources), which
  // a console's HUD gives way to
  float resourcesShown_ = 0;
  // How big the home die looked on the board as it left (homeDieOnBoard):
  // for which show (its die's leaving), and whether it has left yet
  float homeDieOnBoard_ = 0;
  double homeDieMeasuredFor_ = -1;
  bool homeDieLeft_ = false;
  float homeDieOnBoard(const TopFrame &frame, const State &state);
  std::size_t cursor_ = 0;
  // What the buttons cover on the map, as last drawn; and whether the
  // touch panel shows the map as last drawn (so only what changes needs
  // copying to it)
  std::vector<BoardPicture::Area> overBoardAreas_;
  bool screenShowsMap_ = false;
  bool fading_ = false;       // (mid-fade: the map already drawn)
  bool fadeFromMenu_ = false; // (the touch panel fading from the setup's menu)

  CornerPointer pointer_;          // (the board's pointer)
  ScratchPadd::StillFrames still_; // (when the stage can hold its last frame)
  // What the stage last showed (topIsStill): the table's states taken
  // (GameShows::statesTaken), the camera's turn and the selected spot, and when
  std::uint64_t drawnStates_ = 0;
  float drawnTurn_ = 0;
  std::optional<BoardPicture::Spot> drawnSelection_;
  Clock::time_point drawnAt_{};
  // The gaps between the tiles, for the last two boards drawn
  std::array<BoardGaps, 2> gaps_;
  std::size_t olderGaps_ = 0; // (which of gaps_ goes next)

  // The results once a game's won, on the touch panel (ResultsScreen)
  ResultsScreen results_{kTouchWidth, kTouchHeight};
  // Which screen (ScreenFlow), and the menus it shows
  ScreenFlow flow_;
  MenuScreens menus_{
      flow_,
      {.step = [this](ScreenFlow::Event event) { apply(flow_.on(event)); },
       .settingsChanged = [this] { applySettings(); },
       .save = [this](const char *file, std::string_view bytes) { save(file, bytes); },
       .table = [this](const TableAsk &ask) { askTable(ask); }}};
  bool quitting_ = false;
  // The start of a game: the board coming down, the touch panel fading
  std::optional<Clock::time_point> descentStarted_;
};

} // namespace CosmicHex::Handheld::App
