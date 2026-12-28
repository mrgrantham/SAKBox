#include "ScreenPadd.hpp"

#include <CosmicHex/Dice/DiceTray.hpp>
#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/DicePieces.hpp>
#include <CosmicHex/Handheld/GameSoundSamples.hpp>
#include <CosmicHex/Handheld/Palette.hpp>
#include <ScratchPadd/Audio/Messages.hpp>
#include <ScratchPadd/MemoryStats.hpp>
#include <ScratchPadd/StartupSplash/StartupSplash.hpp>
#include <ScratchPadd/Storage/Messages.hpp>
#include <ScratchPadd/Storage/StoragePadd.hpp>
// The title screen's rocket, as the build cooked it for this console
#if defined(__NDS__)
#include "rocket_ds.h"
#elif defined(__3DS__)
#include "rocket_3ds.h"
#else
#include "rocket.h" // (a desktop's)
#endif

#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace CosmicHex::Handheld::App {

namespace Dice = CosmicHex::Dice;

ScreenPadd::ScreenPadd(ScratchPadd::System *system) : Base(system) {
  applySettings();
  hookShows();
  shows_.setSounds(&sounds_);
  sounds_.setSend([this](const ScratchPadd::Audio::PlaySound &play) {
    if (audio_)
      sendTo(audio_, play);
  });
  sounds_.setSendTune([this](const std::optional<ScratchPadd::Audio::PlayMidiSequence> &play) {
    if (!audio_)
      return;
    if (play)
      sendTo(audio_, *play);
    else
      sendTo(audio_, ScratchPadd::Audio::StopMusic{});
  });
  sounds_.setSendStop([this](const ScratchPadd::Audio::StopTagged &stop) {
    if (audio_)
      sendTo(audio_, stop);
  });
  receive<TableSnapshot>([this](const TableSnapshot &snapshot) { onSnapshot(snapshot); });
  // (a table between devices, where the app has one: where it's got. A
  // console without a network, a DS, leaves it out of its program)
  if constexpr (kThisPlatform.network) {
    receive<TableNews>([this](const TableNews &news) {
      menus_.tableNews(news);
      touchDirty_ = true;
    });
    receive<TablesNearby>([this](const TablesNearby &nearby) {
      menus_.tablesNearby(nearby);
      touchDirty_ = true;
    });
  }
  if constexpr (kDrivenFromOutside)
    driveFromOutside();
}

// The screens driven from outside (the desktop app's, a demo build's:
// DemoRunPadd): a tap, a button, the scripted player, the name for this
// run and the code for a table hosted here
void ScreenPadd::driveFromOutside() {
  receive<TapScreen>([this](const TapScreen &tap) {
    scriptedTouch_ = {
        .down = true, .x = static_cast<std::int16_t>(tap.x), .y = static_cast<std::int16_t>(tap.y)};
    scriptedTouchFrames_ = 3;
  });
  receive<PressButton>([this](const PressButton &press) {
    if (press.button >= 0 && press.button < static_cast<int>(Input::kButtons))
      ++scriptedPresses_[static_cast<std::size_t>(press.button)];
  });
  receive<PlayByScript>([this](const PlayByScript &play) { playByScript_ = play.on; });
  receive<ThisRun>([this](const ThisRun &run) { menus_.thisRun(run); });
}

// The game's sounds (GameSoundSamples) given to AudioPadd: on a DS as made
// ready when it was built, IMA-ADPCM compiled in, which it plays from where
// it is (no float work, no copy); elsewhere the ones made in code made again
// as they load, at the mixer's rate (PlatformProfile's
// soundsMadeAsTheyLoad), and a person's own (the sounds folder) in 16 bits
void ScreenPadd::prepare() {
  // A game between devices, where the app lists a table for one
  if constexpr (kThisPlatform.network)
    if (addressOf("SeatTablePadd"))
      menus_.offerTogether();
  audio_ = addressOf("AudioPadd");
  if (!audio_)
    return;
  for (const GameSoundSamples::Rendered &sound : GameSoundSamples::all()) {
    if constexpr (!kThisPlatform.soundsMadeAsTheyLoad)
      sendTo(audio_, ScratchPadd::Audio::LoadSoundImaAdpcm{.name = std::string(sound.name),
                                                           .bytes = sound.bytes,
                                                           .rate = sound.rate});
    else if (sound.file())
      sendTo(audio_, ScratchPadd::Audio::LoadSoundPcm16{
                         .name = std::string(sound.name),
                         .samples = std::make_shared<const std::vector<std::int16_t>>(
                             GameSoundSamples::samples(sound)),
                         .rate = sound.rate});
    else
      sendTo(audio_, ScratchPadd::Audio::LoadMadeSound{.name = std::string(sound.name)});
  }
}

void ScreenPadd::starting() {
  const Clock::time_point startedAt = Clock::now();
  ConsoleScreens::openStage(display_, kStageWidth, kStageHeight); // the stage (the top screen)
  // (on a desktop: its own layout, the panels docked beside the board, or
  // the two screens')
  if constexpr (kOnADesktop)
    stageLayout_ = ConsoleScreens::docksPanels() ? StageLayout::Desktop : StageLayout::TwoScreens;
  if (!display_) {
    system_->stop(); // (no stage to draw on: openStage said why)
    return;
  }
  // The touch panel (the bottom screen): the flat board (BoardPicture),
  // written straight into its one framebuffer when it changes
  touchScreen_.emplace();
  picture_.emplace(kTouchWidth, kTouchHeight, kThisPlatform.recipeSmoothing);
  picture_->setZoomBudget(kThisPlatform.boardZoomBytes);
  bottomScreen_.emplace(kTouchWidth, kTouchHeight);
  bottomScreen_->setMap(&*picture_); // (where the D-pad's pointer steps)
  shows_.setBottomScreen(&*bottomScreen_);
#if !defined(NDEBUG)
  // (debug builds: the list of moves, behind a button, off at first)
  bottomScreen_->setMoveListButton(true);
#endif
  touchCanvas_.emplace(kTouchWidth, kTouchHeight);
  Scene::Renderer &renderer = renderer_.emplace(*display_);
  ConsoleScreens::watchStage(renderer); // (a desktop's recording reads its frames)
  stage_ = ConsoleScreens::stageArea(kStageWidth, kStageHeight);
  loadPieces();
  // The title scene: the 3D title, the rocket, the night sky
  // (fewer stars on the DS: each is two of its 2048 polygons)
  title_.emplace(renderer, Assets::kRocket,
                 ScratchPadd::TitleScene::Settings{.title = "COSMIC HEX",
                                                   .aspect = static_cast<float>(kStageWidth) /
                                                             static_cast<float>(kStageHeight),
                                                   .stars = kThisPlatform.titleStars});
  // Everything drawn from recipes for the game ahead (the map's tile
  // faces and number chips, the touch panel's cards and icons, the stage's
  // faces, chips and cards), now, while the screens are dark,
  // then the title fades in (the user's: drawn a picture a
  // frame during the title, up to a tenth of a second each on a DS, they
  // made the rocket stutter for its first turn). The map's faces first:
  // the stage's are made from them where they're no smaller.
  // (behind a splash, fading in and out while it runs)
  ScratchPadd::StartupSplash splash(renderer, {.width = stage_.width * stage_.scale,
                                               .height = stage_.height * stage_.scale,
                                               .title = "Vibe Coding by James",
                                               .subtitle = "presents",
                                               .words = Palette::kWords,
                                               .softWords = Palette::kDimWords,
                                               .markColour = Palette::kAccent});
  splash.run([this] {
    while (!picture_->prepare()) {
    }
    while (!bottomScreen_->prepare()) {
    }
    loadFacePictures(*renderer_, kThisPlatform, &*picture_, pictures_);
    loadCardPictures(*renderer_, kThisPlatform, pictures_, closeUps_);
  });
  titleStarted_ = Clock::now();
  // (how long the start took, shown on the -watch builds)
  startSeconds_ = secondsSince(startedAt);
  // The build that watches by itself (COSMIC_HEX_WATCH_AT_START: the
  // -watch apps), for unattended runs in an emulator or on a console
  if (kWatchAtStart) {
    menus_.chooseWatching();
    apply(flow_.on(ScreenFlow::Event::Play));
    apply(flow_.on(ScreenFlow::Event::Start));
  }
  // (the self-playing build: a game you play, played by the script)
  if (kScriptedPlay) {
    apply(flow_.on(ScreenFlow::Event::Play));
    apply(flow_.on(ScreenFlow::Event::Start));
  }
  push([this] { frame(); });
}

// The board's pieces, the dice and the pictures they're drawn with, loaded
// into the renderer
void ScreenPadd::loadPieces() {
  if (!renderer_)
    return;
  const BoardPieces pieces;
  pictures_.hexTile = renderer_->load(pieces.hexTile.data());
  pictures_.numberChip = renderer_->load(pieces.numberChip.data());
  pictures_.column = renderer_->load(pieces.column.data());
  station_ = renderer_->load(pieces.station.data());
  colony_ = renderer_->load(pieces.colony.data());
  ship_ = renderer_->load(pieces.ship.data());
  flame_ = renderer_->load(pieces.flame.data());
  stars_ = renderer_->load(pieces.stars.data());
  hexRing_ = renderer_->load(pieces.hexRing.data());
  pictures_.hexRing = hexRing_;
  cornerRing_ = renderer_->load(pieces.cornerRing.data());
  chevron_ = renderer_->load(pieces.chevron.data());
  die_ = renderer_->load(DicePieces(static_cast<float>(Dice::DiceTray::kDieSize)).die.data());
  pictures_.die = die_;
  std::array<Scene::Colour, 5> sides{};
  for (int r = 0; r < CosmicHex::kResources; ++r)
    sides[static_cast<std::size_t>(r)] =
        BoardColours::ofKind(static_cast<CosmicHex::PlanetKind>(r));
  pictures_.homeDie = renderer_->load(homeDie(sides, Palette::kHighlight).data());
#ifdef COSMIC_HEX_TABLE_EFFECTS
  softDisc_ = renderer_->load(ScratchPadd::Effects::SoftDisc(kThisPlatform.shadowSegments).data());
#endif
}

// Each frame: the pad and the stylus, the shows moved on, the touch panel
// drawn when it's changed, and the stage
void ScreenPadd::frame() {
  if (!ConsoleScreens::keepRunning()) {
    system_->stop();
    return;
  }
  // (the stage's size this frame: a desktop window's, as it's resized)
  stage_ = ConsoleScreens::stageArea(kStageWidth, kStageHeight);
  shows_.setStageWidth(static_cast<float>(stage_.width));
  shows_.setNow(Clock::now());
  shows_.setInGame(flow_.screen() == ScreenFlow::Screen::Game);
  playMusic();
  const Input::Touch touch = readInputs();
  const Input::Edges pressed = presses_.buttons();
  // START: the pause menu in a game (and out of it again)
  if (pressed.pressed(Input::Button::Start)) {
    if (flow_.screen() == ScreenFlow::Screen::Game)
      apply(flow_.on(ScreenFlow::Event::Pause));
    else if (flow_.screen() == ScreenFlow::Screen::Paused)
      apply(flow_.on(ScreenFlow::Event::Resume));
  }
  if (quitting_) {
    system_->stop();
    return;
  }
  // SELECT in the measuring build: the effects off, or on again, to compare
  // (what's measured since forgotten)
#ifdef COSMIC_HEX_EFFECTS_METER
  if (pressed.pressed(Input::Button::Select)) {
    effectsHeldOff_ = !effectsHeldOff_;
    effectsMeter_.restart();
  }
#endif
  // Holding X, R and L zoom the map in and out (the user's); without X,
  // L and R are left and right on a choosing screen
  const bool zooming = presses_.pad().isHeld(Input::Button::FaceTop);
  zoomMap(pressed, zooming);
  handleButtons(pressed, zooming);
  handleTouch(touch);
  // (any button, a touch, a desktop's key or click: a ship's close-up to
  // its end, once the input has done what it does: ShipCloseUp)
  if (presses_.wentDown())
    shows_.endCloseUp();
  followTouchPanel();
  profile_.frameStarted();
  {
    // (the shows moved on: the dice stepped among them)
    auto timing = profile_.time(kProfileDice);
    shows_.setInGame(flow_.screen() == ScreenFlow::Screen::Game);
    shows_.frame();
  }
  updateShows();
  if (shows_.takeTouchChanged())
    touchDirty_ = true;
  if (touchDirty_) {
    auto timing = profile_.time(kProfileBottom);
    drawTouchPanel();
  }
  memory_.update();
  prepareMap();
  ConsoleScreens::touchOverStage(resultsOverBoard());
  drawStage();
  profile_.frameEnded();
  push([this] { frame(); });
}

// What's pressed this frame, all of it read before anything acts on any
// (Presses): the pad, the stylus, a desktop's keys and mouse, and what the
// script or a demo presses. While a roll's number shows, any press but START is
// on with the game, and nothing else; the rest is the game's, a desktop's
// commands pressing its buttons first. Returns where the panel's touched
Input::Touch ScreenPadd::readInputs() {
  const std::optional<Input::Keyboard> keys = ConsoleScreens::keyboard();
  const ConsoleScreens::Pointer pointer = ConsoleScreens::pointer().value_or(lastPointer_);
  Input::Gamepad pad = currentState<Input::Gamepad>().value;
  addDriven(pad);
  // (the self-playing builds' player; or, on a desktop or in a demo,
  // asked for: a console's program leaves it out unless it's built to play
  // itself)
  if (kScriptedPlay || (kDrivenFromOutside && playByScript_))
    playScripted(pad);
  Input::Touch touch = scripted(touchScreen_ ? touchScreen_->touched(pad.touch) : Input::Touch{});
  presses_.read({.pad = pad,
                 .touch = touch.down,
                 .keys = keys.value_or(Input::Keyboard{}),
                 .left = pointer.left,
                 .right = pointer.right});
  if (presses_.wentDown() && !presses_.toPause() && flow_.screen() == ScreenFlow::Screen::Game &&
      shows_.goOnFromRoll()) {
    presses_.use();
    shows_.answerTouch();
  }
  // (a desktop's keyboard laid onto the pad: GamePadd)
  if (keys)
    publishState(presses_.keys());
  touch.down = presses_.touch();
  if (followDesktop(pointer))
    touch = scriptedTouch_;
  return touch;
}

void ScreenPadd::zoomMap(const Input::Edges &pressed, bool zooming) {
  if (!picture_)
    return;
  if (zooming && pressed.pressed(Input::Button::R)) {
    picture_->setZoom(picture_->zoom() + 1);
    touchDirty_ = true;
  }
  if (zooming && pressed.pressed(Input::Button::L)) {
    picture_->setZoom(picture_->zoom() - 1);
    touchDirty_ = true;
  }
}

// A pressed button's glow (drawn again while it fades), and a tapped
// button's message, for a second and a half
void ScreenPadd::followTouchPanel() {
  if (menus_.pressing(now()))
    touchDirty_ = true; // (a key's glow fading)
  if (flow_.screen() == ScreenFlow::Screen::Won && results_.moving(now()))
    touchDirty_ = true; // (the hidden Charters turning over, Title's glow)
  if (bottomScreen_) {
    bottomScreen_->setTime(secondsSince(startedAt_), showsNow());
    if (bottomScreen_->pressing() || pressDrawn_)
      touchDirty_ = true;
    pressDrawn_ = bottomScreen_->pressing(); // (and once more, to clear it)
  }
  if (bottomScreen_ && bottomScreen_->showingFeedback()) {
    if (!feedbackSince_) {
      feedbackSince_ = Clock::now();
    } else if (Clock::now() - *feedbackSince_ > std::chrono::milliseconds(1500)) {
      bottomScreen_->clearFeedback();
      feedbackSince_.reset();
      touchDirty_ = true;
    }
  }
}

// Each frame, after the shows moved on (GameShows): the pointer, the
// winner's celebration's end
void ScreenPadd::updateShows() {
  updatePointer();
  updateCelebration();
}

// The map, sharpened (the map's faces at the whole board's size, and the
// touch panel's pictures, are drawn at the start: starting())
void ScreenPadd::prepareMap() {
  if (!picture_)
    return;
  // (what memory's left, where it runs out: the zoom's sharp tiles leave
  // the game its share)
  if (const ScratchPadd::MemoryStats::Heap heap = ScratchPadd::MemoryStats::heap(); heap.roomKnown)
    picture_->setMemoryRoom(heap.room, kThisPlatform.boardZoomReserve);
  if (flow_.screen() == ScreenFlow::Screen::Game && !picture_->ready()) {
    // Zoomed in or out: the map shows the whole board's faces scaled at
    // once, and sharpens a face a frame
    auto timing = profile_.time(kProfileBottom);
    picture_->prepare();
    touchDirty_ = true;
  }
}

// A file kept on the card (the settings': your name, the animations)
void ScreenPadd::save(const char *file, std::string_view bytes) {
  sendTo<ScratchPadd::Storage::StoragePadd>(ScratchPadd::Storage::SaveFile{
      .path = file,
      .bytes = std::make_shared<const ScratchPadd::Storage::Bytes>(bytes.begin(), bytes.end())});
}

// The board's moves, the dice and the shows at the settings' pace (the
// Animations, and the bots' turns: Bots)
void ScreenPadd::applySettings() {
  shows_.setNow(Clock::now());
  shows_.setAnimations(menus_.animations());
  shows_.setCloseUps(menus_.closeUps());
  shows_.setBots(menus_.bots());
  sounds_.setSettings(menus_.sound());
}

// The title's tune on the title and the screens it leads to (a game's own
// starts with the game, GameShows; the win's fanfare plays on to its end)
void ScreenPadd::playMusic() {
  using Screen = ScreenFlow::Screen;
  const Screen screen = flow_.screen();
  if (screen == Screen::Title || screen == Screen::Setup || screen == Screen::People ||
      screen == Screen::Settings || screen == Screen::HowToPlay || screen == Screen::Together ||
      screen == Screen::Join || screen == Screen::Lobby)
    sounds_.playMusic(Tune::Title);
}

} // namespace CosmicHex::Handheld::App
