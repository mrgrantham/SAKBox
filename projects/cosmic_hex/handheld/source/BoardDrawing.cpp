// ScreenPadd's stage: the title scene, the setup's board, and the game's
// board with its pieces (what shows over the board: ShowsOverBoard.cpp)
#include "ScreenPadd.hpp"

#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/BoardView.hpp>
#include <CosmicHex/Handheld/CardPlaces.hpp>
#include <CosmicHex/Handheld/DesignScale.hpp>
#include <CosmicHex/Handheld/DicePieces.hpp>
#include <CosmicHex/Handheld/Palette.hpp>
#include <CosmicHex/Handheld/Platform.hpp>
#include <CosmicHex/Handheld/RecipePixels.hpp>
#include <ScratchPadd/Motion/Motion.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

namespace CosmicHex::Handheld::App {

// The stage, by the screen: the title scene (the title, the settings, How
// to play, and
// once a game's won, but for a desktop's results over the board); the board
// chosen (setup); or the game's board, unless nothing on it has changed.
// (The stage's drawing, its wait for the refresh included, is timed)
void ScreenPadd::drawStage() {
  auto drawing = std::optional<ScratchPadd::FrameProfile::Timing>();
  drawing.emplace(profile_, kProfileTop);
  const ScreenFlow::Screen screen = flow_.screen();
  if (kTitleScene &&
      (screen == ScreenFlow::Screen::Title ||
       (screen == ScreenFlow::Screen::Won && !resultsOverBoard()) ||
       screen == ScreenFlow::Screen::Settings || screen == ScreenFlow::Screen::HowToPlay ||
       screen == ScreenFlow::Screen::Together || screen == ScreenFlow::Screen::Join)) {
    drawTitle();
    return;
  }
  // (L and R don't turn the 3D board: the user's choice)
  if (screen == ScreenFlow::Screen::Setup || screen == ScreenFlow::Screen::People ||
      screen == ScreenFlow::Screen::Lobby) {
    drawSetup();
  } else if (kThisPlatform.holdStillFrames && topIsStill()) {
    // Nothing on the stage has changed: send nothing and let the
    // DS's 3D hardware show the last frame again, which it does by itself
    // from what it was last sent (GBATEK: the rendering engine draws its
    // polygon memory every frame; only a new flush changes it). The time
    // goes to the bots' thread while this waits (on a DS,
    // drawing an unchanged board each frame left them 4% of the CPU)
    auto timing = profile_.time(kProfileWait);
    ConsoleScreens::waitForTheRefresh();
  } else {
    drawBoard(shows_.latest() ? &shows_.latest()->state : nullptr);
    still_.drawn(topMoving());
    drawnSnapshots_ = snapshots_;
    drawnTurn_ = turn_;
    drawnSelection_ = selected_;
    drawnAt_ = Clock::now();
  }
}

// The title scene, turning; its words over it: before a game nothing (the
// menu's on the touch panel), after one who won
void ScreenPadd::drawTitle() {
  boardCamera_.reset();
  if (!title_)
    return;
  auto &title = *title_;
  beginStage(fittedTo(title.camera(), stageAspect()), title.environment());
  title.draw(made(renderer_), static_cast<float>(secondsSince(titleStarted_)));
  // Fading in from black, once the start's work is done
  if (const float in = titleFadedIn(); in < 1)
    made(renderer_).overlay().rectangle(
        0, 0, stage_.width, stage_.height,
        {0, 0, 0, static_cast<std::uint8_t>(std::lround((1 - in) * 255))});
  if (flow_.screen() == ScreenFlow::Screen::Won && shows_.latest()) {
    Scene::Overlay &overlay = made(renderer_).overlay();
    const std::string won = winLine(shows_.latest()->state);
    // (as big as fits across: a shared win's names are longer)
    const float fits = (stage_.width - 16) / Scene::Overlay::textWidth(won, 1.0f);
    overlay.textCentred(stage_.width / 2.0f, stage_.height - 34, won, Palette::kHighlight,
                        std::clamp(fits, 1.0f, 2.0f));
    overlay.text(stage_.width / 2.0f - 60, stage_.height - 16, "A: to the title",
                 Palette::kSoftWords);
  }
  showProfile();
  {
    auto timing = profile_.time(kProfileWait);
    endStage();
  }
}

// A frame of the stage begun: cleared, and its 3D seen by `camera` in the
// stage's part of its Display (all of a console's screen; a desktop
// window's board, beside its dock)
void ScreenPadd::beginStage(const Scene::Camera &camera, const Scene::Environment &environment) {
  made(renderer_).beginFrame(camera, environment);
  if (stage_.view != Scene::Viewport{})
    made(renderer_).beginView(camera, stage_.view);
}

// ...and ended and shown: what was laid out over it in the stage's pixels
// scaled to its points (a desktop's UI size: Overlay::scaleSince), with
// what its window shows beside it (a desktop's docked panels)
void ScreenPadd::endStage() {
  if constexpr (kOnADesktop)
    if (stage_.scale != 1)
      made(renderer_).overlay().scaleSince({}, static_cast<float>(stage_.scale));
  ConsoleScreens::endStageFrame(made(renderer_));
}

// The stage's shape, for the cameras to fit (fittedTo): a desktop window's
// board its own, a console's screen as the cameras were made for
// (fittedAspect: the DS's board at its full size)
float ScreenPadd::stageAspect() const {
  return fittedAspect(static_cast<float>(stage_.width), static_cast<float>(stage_.height),
                      kOnADesktop);
}

// How far the title has faded in from black, 0 to 1, over
// kSecondsTitleFadeIn from when the start's work was done
float ScreenPadd::titleFadedIn() const {
  return std::min(1.0f, static_cast<float>(secondsSince(titleStarted_) / kSecondsTitleFadeIn));
}

// The board's light: the game's (a lamp above and to one side, toon
// bands), or, `flat` of the way to it, bright and even (the setup's: the
// board seen from above looks like the flat map, the user's)
Scene::Environment ScreenPadd::boardEnvironment(float flat) {
  const auto mix = [&](float game, float even) { return game + (even - game) * flat; };
  Scene::Environment environment;
  environment.background = BoardColours::kSpace;
  environment.ambient = {static_cast<std::uint8_t>(mix(120, 235)),
                         static_cast<std::uint8_t>(mix(120, 235)),
                         static_cast<std::uint8_t>(mix(130, 235))};
  const float lamp = 1 - flat;
  environment.addLight(
      {.direction = {-0.4f, -1, -0.5f},
       .colour = {static_cast<std::uint8_t>(200 * lamp), static_cast<std::uint8_t>(200 * lamp),
                  static_cast<std::uint8_t>(190 * lamp)}});
  // (a desktop's softer light: more ambient, and a cool fill from the other
  // side, so the pieces' shaded sides aren't black)
  if constexpr (kSofterLight) {
    environment.ambient = {static_cast<std::uint8_t>(mix(140, 235)),
                           static_cast<std::uint8_t>(mix(140, 235)),
                           static_cast<std::uint8_t>(mix(150, 235))};
    environment.addLight(
        {.direction = {0.5f, -0.6f, 0.6f},
         .colour = {static_cast<std::uint8_t>(60 * lamp), static_cast<std::uint8_t>(66 * lamp),
                    static_cast<std::uint8_t>(84 * lamp)}});
  }
  return environment;
}

// How far the board has come down from above to the game's view since the
// game started (0 to 1, on the dice's curve: slideAcross), or 1 once there
float ScreenPadd::descent() const {
  if (!descentStarted_)
    return 1;
  return slideAcross(static_cast<float>(secondsSince(*descentStarted_)));
}

// The game's board (or none yet), with the dice, the shows and words over
// it and the selection
void ScreenPadd::drawBoard(const State *shown) {
  // (coming down from above at the start of a game: the user's idea)
  const float down = descent();
  if (down >= 1 && descentStarted_) {
    descentStarted_.reset();
    // (down: a moment to look at the board, the game still held, then who
    // goes first; A goes on at once)
    if (flow_.screen() == ScreenFlow::Screen::Game)
      shows_.boardDown();
  }
  // (the game's camera, following the corner you've chosen: CameraFollow;
  // as a desktop's player has moved it: ViewControl; and close to a ship
  // that moves or one you've picked, easing back to that after: the show
  // camera, CameraRig)
  const Scene::Camera game = shows_.boardCamera(view_.apply(follow_.camera(turn_, showsNow())));
  const Scene::Camera camera = fittedTo(cameraBetween(topDownCamera(), game, down), stageAspect());
  beginStage(camera, boardEnvironment(1 - down));
  boardCamera_ = camera; // (the mouse's board: BoardPick)
#ifdef COSMIC_HEX_DESKTOP
  sharpenFaces(camera);
#endif
  if (!shown && descentStarted_)
    shown = &menus_.preview(); // (the game's first state on its way: the same board)
  // (not under another player's panel once it covers the stage: the
  // DS's frame is then the panel's alone)
  const bool covered = shows_.others().inPlace(showsNow());
  if (!covered)
    made(renderer_).draw(stars_, Scene::Transform::identity(),
                         {.shading = Scene::Material::Shading::Unlit});
  if (shown && !covered) {
    auto timing = profile_.time(kProfilePieces);
    drawGaps(*shown, Scene::Transform::identity());
    drawPieces(*shown, Scene::Transform::identity());
#ifdef COSMIC_HEX_TABLE_EFFECTS
    shadowsDrawn_ = motesDrawn_ = 0;
    if (effectsOn())
      drawShadows(*shown, Scene::Transform::identity(), shows_.motionThrough());
#endif
  }
#ifdef COSMIC_HEX_TABLE_EFFECTS
  updateTableEffects(camera);
  if (!covered)
    drawDust(camera);
#endif
  drawShowsOverBoard(TopFrame{made(renderer_), made(renderer_).overlay(), camera,
                              static_cast<float>(stage_.width), static_cast<float>(stage_.height),
                              stageLayout_, pictures_, shows_.names(), showsNow(),
                              static_cast<float>(stage_.scale)});
  // The blockade's chosen hex, ringed on the 3D board too (a touched
  // corner has the pointer over it instead of a ring: the user's)
  if (selected_ && choosingAHex())
    made(renderer_).draw(
        hexRing_, BoardPieces::onHex(selected_->hex),
        {.shading = Scene::Material::Shading::Unlit, .colour = Palette::kHighlight});
  drawSelectedShip();
  // (the hex under a desktop's mouse, ringed faintly)
  if (hovered_ && shown && !covered)
    made(renderer_).draw(
        hexRing_, BoardPieces::onHex(*hovered_),
        {.shading = Scene::Material::Shading::Unlit, .colour = Palette::kSoftWords});
  showProfile();
  {
    auto timing = profile_.time(kProfileWait);
    endStage(); // waits for the screen's refresh
  }
  const Scene::FrameTimes times = made(renderer_).lastFrameTimes();
  const auto spent = [](float milliseconds) {
    return std::chrono::duration_cast<ScratchPadd::FrameProfile::Clock::duration>(
        std::chrono::duration<float, std::milli>(milliseconds));
  };
  profile_.add(kProfileRenderer, spent(times.cpu));
  profile_.add(kProfileOverlay, spent(times.overlay));
#ifdef COSMIC_HEX_EFFECTS_METER
  // (the 3D's own time: not the overlay's words, which the readouts add to)
  effectsMeter_.drawn(now(), times.cpu - times.overlay, made(renderer_).lastFrame().polygons);
#endif
}

// The setup's board, still (the user's: turning didn't help); on
// a change of board, the old one slides out and the new one in, on the
// dice's curve (slideAcross), the way the arrow pointed
void ScreenPadd::drawSetup() {
  const Scene::Camera camera = fittedTo(topDownCamera(), stageAspect());
  boardCamera_.reset();
  beginStage(camera, boardEnvironment(1));
  made(renderer_).draw(stars_, Scene::Transform::identity(),
                       {.shading = Scene::Material::Shading::Unlit});
  const float through = menus_.slideThrough();
  if (through >= 1) {
    drawGaps(menus_.preview(), Scene::Transform::identity());
    drawPieces(menus_.preview(), Scene::Transform::identity());
  } else {
    // One stage's width at the board's distance, across the stage
    const Scene::Vector3 forward = (camera.target - camera.eye).normalised();
    const Scene::Vector3 right = forward.cross(camera.up).normalised();
    const float away = (camera.target - camera.eye).length();
    const float wide = 2 * away * tanHalfField(camera.fieldOfView) *
                       static_cast<float>(stage_.width) / static_cast<float>(stage_.height);
    const auto sign =
        static_cast<float>(menus_.slideWay()); // (+1: the new one comes from the right)
    const auto before = Scene::Transform::translation(right * (-sign * through * wide));
    const auto after = Scene::Transform::translation(right * (sign * (1 - through) * wide));
    drawGaps(menus_.previewBefore(), before);
    drawPieces(menus_.previewBefore(), before);
    drawGaps(menus_.preview(), after);
    drawPieces(menus_.preview(), after);
  }
  // The board's name over it, and anything to know about it (the user's:
  // the four-cluster boards' longer games)
  Scene::Overlay &overlay = made(renderer_).overlay();
  const StartMenu &setup = menus_.setup();
  const bool lobby = kThisPlatform.network && // (the lobby's board)
                     flow_.screen() == ScreenFlow::Screen::Lobby;
  overlay.text(4, 4, lobby ? boardTitleOf(menus_.news().lobby.board) : setup.boardTitle(),
               Palette::kWords);
  if (!lobby && !setup.boardNote().empty())
    overlay.text(4, 16, setup.boardNote().substr(0, kCharsPerLine), Palette::kHighlight);
  showProfile();
  {
    auto timing = profile_.time(kProfileWait);
    endStage();
  }
}

// A dim, see-through grey in the gaps between the tiles (dimmer),
// made when a board is first drawn (another game, or the setup's choice)
void ScreenPadd::drawGaps(const State &state, const Scene::Transform &placement) {
  if (const Scene::Mesh gaps = gapsFor(state))
    made(renderer_).draw(
        gaps, placement,
        {.shading = Scene::Material::Shading::Unlit, .colour = {150, 160, 180}, .alpha = 4});
}

// The gaps between a state's tiles, made again when its tiles aren't the
// ones they were made for
Scene::Mesh ScreenPadd::gapsFor(const State &state) {
  std::vector<CosmicHex::Hex> tiles;
  tiles.reserve(state.planets.size() + state.zone.size());
  for (const CosmicHex::Planet &planet : state.planets)
    tiles.push_back(planet.hex);
  for (const CosmicHex::ZoneSite &site : state.zone)
    tiles.push_back(site.hex);
  for (const BoardGaps &kept : gaps_)
    if (kept.mesh && kept.tiles == tiles)
      return kept.mesh;
  // (in place of the older of the two)
  BoardGaps &replaced = gaps_[olderGaps_];
  olderGaps_ = 1 - olderGaps_;
  if (replaced.mesh)
    made(renderer_).unload(replaced.mesh);
  replaced.mesh = made(renderer_).load(BoardPieces::gapsBetween(tiles).data());
  replaced.tiles = std::move(tiles);
  return replaced.mesh;
}

// A ship at `pose` in `colour`, its engine's flame when it burns
// (swivelled, flickering a little, from the middle of its tail)
void ScreenPadd::drawShip(const ShipPose &pose, const Scene::Transform &placement,
                          Scene::Colour colour, std::uint8_t alpha) {
  if (alpha == 0)
    return;
  // (landing: squashed and spread to keep its volume, its nose dipped, and
  // its dust ring under it: BoardMotion::settling)
  const float spread = 1 / std::sqrt(pose.squash);
  const Scene::Transform at = placement * Scene::Transform::translation(pose.at) *
                              Scene::Transform::rotation({0, 1, 0}, pose.heading) *
                              Scene::Transform::rotation({0, 0, 1}, pose.pitch) *
                              Scene::Transform::scaling({spread, pose.squash, spread});
  made(renderer_).draw(ship_, at,
                       {.shading = Scene::Material::Shading::Toon,
                        .colour = colour,
                        .alpha = alpha,
                        .outline = kOutlinedPieces && alpha == 31});
  if (pose.dust && alpha == 31) {
    const DustRing dust = dustRing(*pose.dust, 2.5f);
    made(renderer_).draw(cornerRing_,
                         placement * Scene::Transform::translation(pose.at) *
                             Scene::Transform::scaling({dust.spread, 1, dust.spread}),
                         dust.material);
  }
  if (pose.flame <= 0)
    return;
  const float flicker = 0.85f + 0.15f * std::sin(static_cast<float>(gameNow()) * 47);
  const float length = 0.65f * pose.flame * flicker;
  made(renderer_).draw(
      flame_,
      at * Scene::Transform::translation({-0.27f, 0.21f, 0}) *
          Scene::Transform::rotation({0, 1, 0}, pose.gimbal) *
          Scene::Transform::scaling({length, 1, 1}),
      {.shading = Scene::Material::Shading::Unlit, .colour = {255, 110, 40}, .alpha = alpha});
}

// A board's tiles, chips, stations and ships, placed by `placement`
void ScreenPadd::drawPieces(const State &state, const Scene::Transform &placement) {
  // How far through the latest move's animation (0 to 1)
  const float t = shows_.motionThrough();
  drawTiles(state, placement, t);
  drawStations(state, placement, t);
  drawShips(state, placement, t);
}

// A tile with its face (Art.hpp); turning over, lifted a little,
// its face-down side first, then its face, about the axis across
void ScreenPadd::drawTile(CosmicHex::Hex hex, std::optional<float> turn, CosmicHex::Art::Face down,
                          CosmicHex::Art::Face up, const Scene::Transform &placement) {
  const auto showing = [&](CosmicHex::Art::Face face) {
    // (a face that didn't load: its colour)
    if (!pictures_.faces[static_cast<std::size_t>(face)])
      return Scene::Material{.shading = Scene::Material::Shading::Toon,
                             .colour = BoardColours::ofFace(face)};
    return Scene::Material{.shading = Scene::Material::Shading::Toon,
                           .texture = pictures_.faces[static_cast<std::size_t>(face)]};
  };
  if (!turn) {
    made(renderer_).draw(pictures_.hexTile, placement * BoardPieces::onHex(hex), showing(up));
    return;
  }
  const float half = 1.5707963f;
  const bool upSide = *turn > half;
  const auto lift = Scene::Transform::translation({0, 0.6f * std::sin(*turn), 0});
  const auto spin = Scene::Transform::rotation({1, 0, 0}, upSide ? *turn - 2 * half : *turn);
  made(renderer_).draw(pictures_.hexTile, placement * BoardPieces::onHex(hex) * lift * spin,
                       showing(upSide ? up : down));
}

// The planets and the zone's finds, `t` of the way through the latest
// move's animation
void ScreenPadd::drawTiles(const State &state, const Scene::Transform &placement, float t) {
  // (a home whose die is out: its place left empty, the die and the space
  // where the tile was drawn by its show: HomePayShow)
  const auto dieOutOf = shows_.homePay().dieOutOf(showsNow());
  const auto dieOut = dieOutOf ? CardPlaces::homeOf(state, *dieOutOf) : std::nullopt;
  for (std::size_t i = 0; i < state.planets.size(); ++i) {
    // (one turned over is shown big first: face down here till it's
    // back, then simply face up: Discovery)
    const CosmicHex::Hex hex = state.planets[i].hex;
    if (hex == dieOut)
      continue;
    if (shows_.discovery().stillToShow(hex, showsNow())) {
      if (!shows_.discovery().flying(hex, showsNow()))
        drawTile(hex, std::nullopt, CosmicHex::Art::Face::PlanetFaceDown,
                 CosmicHex::Art::Face::PlanetFaceDown, placement);
      continue;
    }
    const bool shownBig = shows_.discovery().shownBig(hex);
    const auto turn = shownBig ? std::nullopt : shows_.motion().planetTurn(i, t);
    drawTile(hex, turn, CosmicHex::Art::Face::PlanetFaceDown, faceOf(state.planets[i]), placement);
    // its number chip, once it's lying face up; one just
    // turned over drops onto it from above and settles (a
    // short bounce on a curve, the same every time)
    const int number = chipOf(state.planets[i]);
    const Scene::Texture chip = pictures_.chips[static_cast<std::size_t>(number)];
    if (number > 0 && !turn && chip) {
      float drop = 0;
      if (shows_.motion().planetTurn(i, 0) && !shownBig) {
        const double since = shows_.sinceLanded();
        const float landed = ScratchPadd::Motion::along(
            ScratchPadd::Motion::Curve::Settle, static_cast<float>(since / kSecondsChipDrop));
        drop = since < 0 ? kChipDropHeight : (1 - landed) * kChipDropHeight;
      }
      made(renderer_).draw(
          pictures_.numberChip,
          placement * BoardPieces::onHex(state.planets[i].hex) *
              Scene::Transform::translation({0, drop, 0}),
          Scene::Material{.shading = Scene::Material::Shading::Toon, .texture = chip});
    }
  }
  for (std::size_t i = 0; i < state.zone.size(); ++i) {
    const CosmicHex::Hex hex = state.zone[i].hex;
    if (shows_.discovery().stillToShow(hex, showsNow())) {
      if (!shows_.discovery().flying(hex, showsNow()))
        drawTile(hex, std::nullopt, CosmicHex::Art::Face::FindFaceDown,
                 CosmicHex::Art::Face::FindFaceDown, placement);
    } else
      drawTile(hex,
               shows_.discovery().shownBig(hex) ? std::nullopt : shows_.motion().siteTurn(i, t),
               CosmicHex::Art::Face::FindFaceDown, faceOf(state.zone[i]), placement);
  }
}

// Stations and colonies, one just built dropping in with a puff of
// dust (BoardMotion's landing)
void ScreenPadd::drawStations(const State &state, const Scene::Transform &placement, float t) {
  const auto toon = [](Scene::Colour colour) {
    return Scene::Material{
        .shading = Scene::Material::Shading::Toon, .colour = colour, .outline = kOutlinedPieces};
  };
  for (std::size_t i = 0; i < state.stations.size(); ++i) {
    const CosmicHex::Station &station = state.stations[i];
    const Landing landing = shows_.motion().landing(i, t);
    const Scene::Transform corner = placement * BoardPieces::onCorner(station.at);
    made(renderer_).draw(station.colony ? colony_ : station_,
                         corner * Scene::Transform::translation({0, landing.drop, 0}) *
                             Scene::Transform::scaling({1, landing.squash, 1}),
                         toon(BoardColours::ofPlayer(station.owner)));
    if (landing.dust) {
      // (from under it out to three times a ring's size)
      const DustRing dust = dustRing(*landing.dust);
      made(renderer_).draw(cornerRing_,
                           corner * Scene::Transform::scaling({dust.spread, 1, dust.spread}),
                           dust.material);
    }
  }
}

// Ships, flying from where they were, nose first, their engines
// burning as they speed up (BoardMotion); the winner's flying round above
// it instead, once someone's won; and the blockade, swooping to its planet
void ScreenPadd::drawShips(const State &state, const Scene::Transform &placement, float t) {
  for (std::size_t i = 0; i < state.ships.size(); ++i)
    if (!shows_.celebration() || state.ships[i].owner != state.winner)
      drawShip(shows_.motion().ship(i, t), placement, BoardColours::ofPlayer(state.ships[i].owner));
  if (shows_.celebration() && state.winner >= 0)
    for (std::size_t i = 0; i < shows_.celebration()->ships(); ++i)
      drawShip(shows_.celebration()->pose(i, showsNow()), placement,
               BoardColours::ofPlayer(state.winner),
               static_cast<std::uint8_t>(31 * shows_.celebration()->fadedIn(i, showsNow())));
  if (const auto pose = shows_.motion().blockade(t))
    drawShip(*pose, placement, BoardColours::kBlockade);
}

// Where you may choose on the board: a ring at each corner a touched ship
// can reach, fuel's orange where the move takes a fuel, or where a build
// may go; and the board's pointer (the user's: a white chevron)
void ScreenPadd::drawSelectedShip() {
  if (!bottomScreen_ || !shows_.latest())
    return;
  const std::vector<CosmicHex::Corner> fuel = bottomScreen_->placingCornersWithFuel();
  for (const CosmicHex::Corner &corner : bottomScreen_->placingCorners()) {
    const bool withFuel = std::ranges::find(fuel, corner) != fuel.end();
    made(renderer_).draw(cornerRing_, BoardPieces::onCorner(corner),
                         {.shading = Scene::Material::Shading::Unlit,
                          .colour = withFuel ? kFuelOrange : Palette::kHighlight});
  }
  // Where the blockade can go (a 7): a ring round each planet
  for (const CosmicHex::Hex &hex : bottomScreen_->placingHexes())
    made(renderer_).draw(
        hexRing_, BoardPieces::onHex(hex),
        {.shading = Scene::Material::Shading::Unlit, .colour = Palette::kHighlight});
  // The pointer (CornerPointer): turning and bobbing over the corner in
  // focus, as shown as it's faded in, gliding between corners
  const auto look = pointer_.at(showsNow());
  if (!look)
    return;
  const auto t = static_cast<float>(showsNow());
  constexpr float kTurn = 2 * kPi; // (a whole turn, radians)
  const float bob = 0.06f * std::sin(t * kTurn * 0.8f);
  const Scene::Transform from = BoardPieces::pointerAt(look->from),
                         to = BoardPieces::pointerAt(look->to);
  const auto between = [&](int axis) {
    return from.m[static_cast<std::size_t>(axis)][3] +
           (to.m[static_cast<std::size_t>(axis)][3] - from.m[static_cast<std::size_t>(axis)][3]) *
               look->along;
  };
  // A tap (CornerPointer::tap): down from where it hovers to the top of
  // what's at the corner (a ship, a station, the board), and the dust a
  // new building raises where it touches
  constexpr float kHover = 0.8f;
  const float surface = BoardPieces::topAt(shows_.latest()->state, look->to);
  const float hover = between(1) + kHover + bob * (1 - std::clamp(look->dip, 0.0f, 1.0f));
  const float height = hover + (between(1) + surface - hover) * look->dip;
  if (look->dust) {
    const DustRing dust = dustRing(*look->dust);
    made(renderer_).draw(
        cornerRing_,
        Scene::Transform::translation({between(0), between(1) + surface, between(2)}) *
            Scene::Transform::scaling({dust.spread, 1, dust.spread}),
        dust.material);
  }
  made(renderer_).draw(chevron_,
                       Scene::Transform::translation({between(0), height, between(2)}) *
                           Scene::Transform::rotation({0, 1, 0}, t * 2.2f),
                       {.shading = Scene::Material::Shading::Unlit,
                        .colour = {255, 255, 255},
                        .alpha = static_cast<std::uint8_t>(std::lround(31 * look->shown)),
                        .doubleSided = true});
}

#ifdef COSMIC_HEX_TABLE_EFFECTS
// ------------------------------------------------- The board's effects

// Brief, so off with the animations (the Animations setting's Off: no
// shows, so nothing to add to); and in the measuring build, while SELECT
// holds them off to compare
bool ScreenPadd::effectsOn() const {
#ifdef COSMIC_HEX_EFFECTS_METER
  if (effectsHeldOff_)
    return false;
#endif
  return menus_.animations() != Animations::Off;
}

// Each frame of the game's board: the dice's table laid down as they're
// thrown (where the camera looks, across its view, staying there as the
// camera moves), their hits' dust while they roll, a ship's as it lands,
// and the dust moved on
void ScreenPadd::updateTableEffects(const Scene::Camera &camera) {
  if (!effectsOn())
    tableEffects_.clear();
#ifdef COSMIC_HEX_DESKTOP
  const RollDice &roll = shows_.roll();
  if (diceOnTable() && !roll.idle()) {
    if (!diceTable_ || roll.thrownAt() != diceThrownAt_) {
      diceThrownAt_ = roll.thrownAt();
      // (laid as they were thrown, where their pieces were found:
      // diceObstacles; else here)
      if (!diceTableLaid_ || !diceTable_)
        diceTable_ = trayOnTable(camera, camera.target);
      diceTableLaid_ = false;
      tableEffects_.diceThrown();
    }
    if (effectsOn() && roll.stage() == RollDice::Stage::Rolling)
      tableEffects_.diceRolling(roll.tray(), *diceTable_, showsNow());
  }
#else
  (void)camera;
#endif
  if (!effectsOn())
    return;
  std::optional<Scene::Vector3> landing;
  if (const auto ship = shows_.motion().flyingShip())
    landing = shows_.motion().shipAt(*ship, 1);
  tableEffects_.shipMoving(shows_.sinceLanded(), landing);
  tableEffects_.update(showsNow());
}

// A soft shadow on the board under `foot` (the bottom of something),
// `radius` across where it stands (ScratchPadd's ShadowBlob)
void ScreenPadd::drawShadow(const Scene::Vector3 &foot, float radius) {
  if (const auto blob =
          ScratchPadd::Effects::shadowUnder(foot, 0, radius, {.darkest = kShadowDarkest})) {
    ++shadowsDrawn_;
    made(renderer_).draw(
        softDisc_, blob->where,
        {.shading = Scene::Material::Shading::Unlit, .colour = {0, 0, 6}, .alpha = blob->alpha});
  }
}

// Shadows under the stations and colonies (one dropping in, its shadow
// growing darker as it comes down) and the ships (lighter as they hop),
// the winner's flying round and the blockade's swoop: `t` of the way
// through the latest move, as drawPieces has them
void ScreenPadd::drawShadows(const State &state, const Scene::Transform &placement, float t) {
  for (std::size_t i = 0; i < state.stations.size(); ++i) {
    const CosmicHex::Station &station = state.stations[i];
    const Landing landing = shows_.motion().landing(i, t);
    drawShadow(placement.apply(BoardPieces::at(station.at) + Scene::Vector3{0, landing.drop, 0}),
               station.colony ? kColonyShadow : kStationShadow);
  }
  for (std::size_t i = 0; i < state.ships.size(); ++i)
    if (!shows_.celebration() || state.ships[i].owner != state.winner)
      drawShadow(placement.apply(shows_.motion().ship(i, t).at), kShipShadow);
  if (shows_.celebration() && state.winner >= 0)
    for (std::size_t i = 0; i < shows_.celebration()->ships(); ++i)
      drawShadow(placement.apply(shows_.celebration()->pose(i, showsNow()).at), kShipShadow);
  if (const auto pose = shows_.motion().blockade(t))
    drawShadow(placement.apply(pose->at), kShipShadow);
}

// The dust's motes, each a soft disc facing the camera, a little above
// where it is (so the board doesn't cut its lower half), fading as it goes
void ScreenPadd::drawDust(const Scene::Camera &camera) {
  tableEffects_.dust().forEach([&](const ScratchPadd::Effects::Mote &mote) {
    const auto alpha = static_cast<std::uint8_t>(std::lround(kDustAlpha * mote.opacity()));
    if (alpha == 0)
      return;
    ++motesDrawn_;
    const float size = mote.size();
    made(renderer_).draw(
        softDisc_,
        ScratchPadd::Effects::facing(camera, {mote.at.x, mote.at.y + 0.8f * size, mote.at.z}, size),
        {.shading = Scene::Material::Shading::Unlit, .colour = kDustColour, .alpha = alpha});
  });
}
#endif // COSMIC_HEX_TABLE_EFFECTS

#ifdef COSMIC_HEX_DESKTOP
// ------------------------------------------- A desktop's dice on the table

// The dice on the table in the app's own layout, the board the window's;
// the glass over it in the two screens', as a console has them
bool ScreenPadd::diceOnTable() const { return ConsoleScreens::docksPanels(); }

// Dice about to be thrown (a roll's, who goes first's): on the table, it's
// laid where the camera looks (who goes first's under its band), and the
// pieces standing there are in their way, each a box the dice bounce off (TrayObstacles: how the
// dice land, never what they say). None in the two screens' layout
std::vector<Dice::Obstacle> ScreenPadd::diceObstacles(GameShows::Thrown thrown) {
  if (!diceOnTable() || !boardCamera_)
    return {};
  const auto width = static_cast<float>(stage_.width), height = static_cast<float>(stage_.height);
  diceTable_ = thrown == GameShows::Thrown::WhoGoesFirst
                   ? trayUnder(*boardCamera_, width, height, firstRollBandBottom(width, height),
                               static_cast<float>(FirstRollShow::kDieSize))
                   : trayOnTable(*boardCamera_, boardCamera_->target);
  diceTableLaid_ = true;
  if (!shows_.latest())
    return {};
  const State &state = shows_.latest()->state;
  std::vector<StandingPiece> pieces;
  pieces.reserve(state.stations.size() + state.ships.size() + 1);
  for (const CosmicHex::Station &station : state.stations)
    pieces.push_back(
        {.at = BoardPieces::at(station.at),
         .reach = station.colony ? kColonyReach : kStationReach,
         .height = station.colony ? BoardPieces::kColonyTop : BoardPieces::kStationTop});
  for (std::size_t i = 0; i < state.ships.size(); ++i)
    pieces.push_back({.at = shows_.motion().ship(i, 1).at,
                      .reach = kShipReach,
                      .height = BoardPieces::kShipTop});
  if (const auto pose = shows_.motion().blockade(1))
    pieces.push_back({.at = pose->at, .reach = kShipReach, .height = BoardPieces::kShipTop});
  return obstaclesInTray(pieces, *diceTable_);
}

// The tile faces drawn at the size the nearest tile shows on the window's
// board (its pixels: the stage's points times the UI size), a few a frame
// when that changes (the window, the UI size, a zoom): the consoles' very
// drawings, only sharper; until then, as the start drew them (a 3DS's 64
// pixels)
void ScreenPadd::sharpenFaces(const Scene::Camera &camera) {
  if (!sharpFaces_)
    sharpFaces_ = std::make_unique<SharpFaces<Scene::Texture>>(
        CosmicHex::Art::kFaces,
        [this](int face, int size) {
          // (smoothed less from 256: as smooth to the eye there, at a
          // quarter of the work)
          const std::vector<Scene::Colour> pixels =
              recipePixels(CosmicHex::Art::recipeOf(static_cast<CosmicHex::Art::Face>(face)), size,
                           size >= 256 ? ScratchPadd::TextureRecipe::Smoothing::Coarse
                                       : ScratchPadd::TextureRecipe::Smoothing::Fine);
          return pixels.empty() ? Scene::Texture{}
                                : made(renderer_).load(Scene::TextureImage{size, size, pixels});
        },
        [this](const Scene::Texture &texture) {
          if (texture && renderer_)
            made(renderer_).unload(texture);
        });
  const auto pixelsHigh = static_cast<float>(stage_.height * stage_.scale);
  if (faceSharpness_.update(tilePixelsAcross(camera, pixelsHigh)))
    sharpFaces_->want(faceSharpness_.size());
  sharpFaces_->step();
  if (const std::vector<Scene::Texture> *faces = sharpFaces_->current())
    for (std::size_t i = 0; i < faces->size() && i < pictures_.faces.size(); ++i)
      if ((*faces)[i])
        pictures_.faces[i] = (*faces)[i];
}

// Who goes first's dice on the table: their soft shadows under them (the
// last round's shrinking with them)
void ScreenPadd::drawFirstRollShadows() {
  const FirstRollShow &show = shows_.firstRoll();
  if (!diceTable_ || !effectsOn() || show.sorted(showsNow()) > 0)
    return;
  const Scene::Transform &table = *diceTable_;
  const auto shadowsOf = [&](const Dice::DiceInTurn &dice, float size) {
    const auto half = static_cast<float>(dice.dieSize() / 2) * size;
    for (int p = 0; p < Dice::DiceInTurn::kMostDice; ++p) {
      if (!dice.thrown(p))
        continue;
      const cyclone::Vector3 at = dice.position(p);
      const auto toFloat = [](cyclone::real r) {
        return static_cast<float>(static_cast<double>(r));
      };
      drawShadow(table.apply({toFloat(at.x), toFloat(at.y) - half, toFloat(at.z)}),
                 kDieShadow * size * static_cast<float>(dice.dieSize() / Dice::DiceTray::kDieSize));
    }
  };
  if (const Dice::DiceInTurn *leaving = show.leaving())
    shadowsOf(*leaving, 1 - show.gone(showsNow()));
  if (const Dice::DiceInTurn *dice = show.dice())
    shadowsOf(*dice, 1);
}

// The roll's dice on the table, outlined as the pieces are, their shadows
// under them, shrinking away as the glass would be pulled; once they've
// settled, the roll in the middle of the board (rollBadgeOnTable)
void ScreenPadd::drawDiceOnTable(const TopFrame &frame) {
  const RollDice &dice = shows_.roll();
  if (dice.idle() || !pictures_.die || !diceTable_)
    return;
  const Scene::Transform &table = *diceTable_;
  const Dice::DiceTray &tray = dice.tray();
  const auto toFloat = [](cyclone::real r) { return static_cast<float>(static_cast<double>(r)); };
  const float gone = goneFromTable(tray.offset());
  constexpr auto kHalfDie = static_cast<float>(Dice::DiceTray::kDieSize / 2) * kTrayOnTable;
  for (int d = 0; d < 2; ++d) {
    const cyclone::Vector3 at = tray.position(d);
    const cyclone::Quaternion turn = tray.orientation(d);
    const Scene::Vector3 position{toFloat(at.x), toFloat(at.y), toFloat(at.z)};
    const Scene::Transform where =
        dieOnTable(table, position,
                   {toFloat(turn.r), toFloat(turn.i), toFloat(turn.j), toFloat(turn.k)}, gone);
    made(renderer_).draw(pictures_.die, where,
                         {.shading = Scene::Material::Shading::Lit, .outline = kOutlinedPieces});
    if (effectsOn()) {
      const Scene::Vector3 centre = where.position();
      drawShadow({centre.x, centre.y - kHalfDie * (1 - gone), centre.z}, kDieShadow * (1 - gone));
    }
  }
  // (in the same place whatever the roll, not over where the dice landed:
  // the user's)
  drawRollWords(frame, dice);
}
#endif // COSMIC_HEX_DESKTOP

} // namespace CosmicHex::Handheld::App
