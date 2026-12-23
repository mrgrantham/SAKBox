// ScreenPadd's shows: what shows over the board on the stage for a while
// (TopShows, drawn by TopViews), the HUD and the banners, the close-ups
// they show, each show's update a frame, and whether the stage is still
#include "ScreenPadd.hpp"

#include <CosmicHex/Handheld/BoardPick.hpp>

#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/CardPlaces.hpp>
#include <CosmicHex/Handheld/DicePieces.hpp>
#include <CosmicHex/Handheld/Hud.hpp>
#include <CosmicHex/Handheld/MoveSpots.hpp>
#include <CosmicHex/Handheld/OtherPlayers.hpp>
#include <CosmicHex/Handheld/Palette.hpp>
#include <CosmicHex/Handheld/Platform.hpp>
#include <CosmicHex/Handheld/RecipePixels.hpp>
#include <ScratchPadd/Motion/Motion.hpp>
#include <ScratchPadd/TextureRecipe/TextureRecipe.hpp>

#include <spdlog/spdlog.h>

#include <algorithm>
#include <cstdio>

namespace CosmicHex::Handheld::App {

// What shows over the board for a while (TopViews; on a DS words are on
// a layer over every shape, so only one at a time: GameShows::overBoard)
void ScreenPadd::drawShowsOverBoard(const TopFrame &frame) {
  // The roll's dice (behind another player's view they wait unseen: the
  // game's held)
  const double t = showsNow();
  if (!shows_.others().showing(t)) {
#ifdef COSMIC_HEX_DESKTOP
    if (diceOnTable())
      drawDiceOnTable(frame);
    else
#endif
      drawRoll(frame, shows_.roll());
  }
  const auto &latest = shows_.latest();
  if (!latest) {
    drawText(frame);
    return;
  }
  const TableSnapshot &snapshot = *latest;
  const State &state = snapshot.state;
  const int you = shows_.you();
  // (a roll's pay, over the board, the HUD's words still showing: the
  // bots' cards fly to their rows of the points bars)
  if (shows_.rollPay().moving(t))
    drawRollPay(frame, shows_.rollPay(), state, you);
  // (your cards gained, as Show resources shows them)
  if (you >= 0 && shows_.hand().showing(t) && !shows_.cards().showing(t))
    drawGained(frame, state.player[static_cast<std::size_t>(you)].resources, shows_.hand());
  // (Show resources, over the board, under the views below; how far its
  // cards are in, for the HUD drawn after them)
  resourcesShown_ = drawResources(frame, state.player[static_cast<std::size_t>(infoPlayer(state))],
                                  shows_.cards());
  // (the HUD fading out under a show taking the stage, and back in under
  // it as it gives the stage back)
  if (shows_.overBoard() != GameShows::OverBoard::Hud && shows_.hudShown() > 0)
    drawHudLayer(frame);
  switch (shows_.overBoard()) {
  case GameShows::OverBoard::FirstRoll:
#ifdef COSMIC_HEX_DESKTOP
    // (on the table in the app's own layout, as a roll's dice are)
    if (diceOnTable() && diceTable_) {
      const Scene::Transform &table = *diceTable_;
      drawFirstRollShadows();
      drawFirstRoll(frame, snapshot.firstRoll, shows_.firstRoll(), &table);
      break;
    }
#endif
    drawFirstRoll(frame, snapshot.firstRoll, shows_.firstRoll());
    break;
  case GameShows::OverBoard::OtherPlayers:
    for (const PanelShow::Drawn &drawn : shows_.others().drawn(t))
      drawOtherPlayer(frame, viewOf(state, drawn.which), drawn.down, drawn.across);
    break;
  case GameShows::OverBoard::Discovery:
    // (salvage's cards over its find, the find's words dimmed under them)
    drawDiscovery(frame, shows_.discovery(), closeUps_.face, closeUps_.back,
                  shows_.salvage().dim(t));
    drawSalvage(frame, shows_.salvage(), state, you);
    break;
  case GameShows::OverBoard::Salvage:
    drawSalvage(frame, shows_.salvage(), state, you);
    break;
  case GameShows::OverBoard::Pick:
    // (the picker's choice is open while its show is)
    if (bottomScreen_)
      if (const auto &choice = bottomScreen_->resourceChoice())
        drawPick(frame, shows_.pick(), choice->title,
                 state.player[static_cast<std::size_t>(state.turn)].resources, state.settings,
                 BoardColours::ofPlayer(state.turn));
    drawBanner(made(renderer_).overlay());
    break;
  case GameShows::OverBoard::HomePay:
    drawHomePay(frame, shows_.homePay(), state,
                you >= 0 && shows_.homePay().current()->player == you,
                homeDieOnBoard(frame, state));
    // (its die waiting out for the game: the banner over it, the picker's
    // CHOOSE A RESOURCE as the star's choice opens)
    if (shows_.homePay().waitingForGame(t))
      drawBanner(made(renderer_).overlay());
    break;
  case GameShows::OverBoard::CardPlay:
    drawCardPlay(frame, shows_.cardPlay(), state, you);
    break;
  case GameShows::OverBoard::Dealt:
    drawDealtCards(frame, shows_.dealt(), bottomScreen_ ? bottomScreen_->keepChosen() : -1);
    break;
  case GameShows::OverBoard::Hud:
    drawText(frame);
    break;
  }
  // (a desktop's results over the board's middle: the board dimmed)
  if (resultsOverBoard())
    drawDimmedBoard(frame);
}

// How big the home die looked on the board as it left (homeDieAcrossOnBoard),
// which its size facing you grows from: measured each frame until it has
// risen out of its place, then kept for the rest of its show, so the camera
// easing back meanwhile (the move's close-up) doesn't change it
float ScreenPadd::homeDieOnBoard(const TopFrame &frame, const State &state) {
  const HomePayShow &show = shows_.homePay();
  const HomePayShow::Pay *pay = show.current();
  const auto die = show.die(showsNow());
  if (!pay || !die)
    return homeDieOnBoard_;
  const bool anotherShow = show.outAt() != homeDieMeasuredFor_;
  if (anotherShow || (!homeDieLeft_ && die->lifted <= kHomeDieRisen))
    if (const std::optional<Hex> home = CardPlaces::homeOf(state, pay->player))
      homeDieOnBoard_ =
          homeDieAcrossOnBoard(frame.camera, frame.height, BoardPieces::centre(*home));
  homeDieMeasuredFor_ = show.outAt();
  homeDieLeft_ = (homeDieLeft_ && !anotherShow) || die->lifted > kHomeDieRisen;
  return homeDieOnBoard_;
}

// Over the board: the HUD; on your move, the list of moves when it's on;
// the held tag and the banner
void ScreenPadd::drawText(const TopFrame &frame) {
  Scene::Overlay &overlay = made(renderer_).overlay();
  if (!shows_.latest())
    return;
  drawHudLayer(frame);
  drawWatchReadouts(overlay);
  // (the list of moves: debug builds only, when turned on)
  if (shows_.playing() && shows_.latest()->yourMove &&
      shows_.shownInfo() == BottomScreen::Info::None && !shows_.cards().showing(showsNow()) &&
      bottomScreen_ && bottomScreen_->showingMoveList())
    drawMoves(overlay);
  drawHeldTag(overlay);
  drawBanner(overlay);
#ifdef COSMIC_HEX_DESKTOP
  drawHover(overlay);
#endif
}

#ifdef COSMIC_HEX_DESKTOP
// What's said of the hex under a desktop's mouse (BoardPick::wordsFor), in
// a box by the pointer, kept on the stage
void ScreenPadd::drawHover(Scene::Overlay &overlay) {
  if (!hovered_ || !shows_.latest())
    return;
  const std::optional<std::string> words = BoardPick::wordsFor(shows_.latest()->state, *hovered_);
  if (!words)
    return;
  // (as much bigger as a desktop draws its words: desktopGrowth; its box
  // apart from the pointer, so as not to sit under it)
  const auto width = static_cast<float>(stage_.width), height = static_cast<float>(stage_.height);
  const float growth = desktopGrowth(stageLayout_, width, height);
  constexpr float kPad = 4, kBelow = 14, kRight = 8;
  const float pad = kPad * growth;
  const float w = Scene::Overlay::textWidth(*words, growth) + 2 * pad;
  const float h = Scene::Overlay::lineHeight(growth) + 2 * pad;
  const float x = std::clamp(lastPointer_.x + kRight, 0.0f, width - w);
  const float y = std::clamp(lastPointer_.y + kBelow, 0.0f, height - h);
  overlay.rectangle(x, y, w, h, {12, 18, 30, 220});
  overlay.text(x + pad, y + pad, *words, Palette::kWords, growth);
}
#endif // COSMIC_HEX_DESKTOP

// The HUD (Hud.hpp), as far as it's shown: each player's points, initials
// and score, the turn's outline easing from the last turn's row to this
// one; badges, yours when playing, the turn's when watching; the round;
// the last move in words (not under a view you opened, nor under your
// hand's cards rising over it); on a console, none under Show resources
void ScreenPadd::drawHudLayer(const TopFrame &frame) {
  const auto &latest = shows_.latest();
  if (!latest)
    return;
  const State &state = latest->state;
  const double t = showsNow();
  const bool lastMoveShows =
      !latest->lastMoves.empty() && shows_.shownInfo() == BottomScreen::Info::None &&
      !shows_.cards().showing(t) && !shows_.others().showing(t) && !shows_.hand().showing(t);
  // (on a console's screen, or a desktop's board too low for the band above
  // the cards, out as Show resources' cards come in, its PAUSED band and
  // cards where the top rows were, and back as they go)
  const float hudGivenWay = hudGivesWayToHeldBand(stageLayout_, static_cast<float>(stage_.width),
                                                  static_cast<float>(stage_.height))
                                ? resourcesShown_
                                : 0;
  drawHud(
      frame, state,
      {.outlineRow = shows_.outlineRow(),
       .badgesOf = shows_.you() >= 0 ? shows_.you() : state.turn,
       .pops = &shows_.scorePops(),
       .names = &shows_.names(),
       .lastMove = lastMoveShows ? std::string_view(latest->lastMoves.back()) : std::string_view(),
       .winner =
           hudWinner(state, state.winner < 0 ? std::string() : winLine(state), resultsOverBoard()),
       .turnLine = lastMoveShows ? turnLineLook() : std::nullopt,
       .shown = shows_.hudShown() * (1 - hudGivenWay)});
}

// A bot's turn just ended, in a line over the last move (GameShows::turnLine)
std::optional<HudTurnLine> ScreenPadd::turnLineLook() const {
  const auto line = shows_.turnLine();
  if (!line)
    return std::nullopt;
  return HudTurnLine{.player = line->turn->player,
                     .who = line->turn->who,
                     .what = line->turn->what,
                     .shown = line->shown};
}

// The -watch builds: memory, measured, above the last move; and the bots'
// search, how many games a move and where its time went. A debug build:
// the memory, and each thread's stack
void ScreenPadd::drawWatchReadouts(Scene::Overlay &overlay) {
  static constexpr Scene::Colour kReadout{120, 220, 160};
  if (kMemoryOnStage && !memory_.line().empty())
    overlay.text(4, stage_.height - 26, memory_.line().substr(0, kCharsPerLine), kReadout);
  if (kMemoryOnStage && !memory_.stacks().empty())
    overlay.text(4, stage_.height - 62, memory_.stacks().substr(0, kCharsPerLine), kReadout);
  if (kWatchAtStart && shows_.latest()->botGames > 0) {
    char games[32];
    std::snprintf(games, sizeof games, "bot: %d games a move", shows_.latest()->botGames);
    overlay.text(4, stage_.height - 50, games, kReadout);
    // Where its time went, in ms: guessing, the tree, the rollouts,
    // judging; and rollout moves a game
    const GameBots::SearchTimes &t = shows_.latest()->botSearch;
    if (t.games > 0) {
      char where[64];
      std::snprintf(
          where, sizeof where, "g%lld t%lld r%lld j%lld m%lld",
          static_cast<long long>(t.guessing / 1000), static_cast<long long>(t.descending / 1000),
          static_cast<long long>(t.rollingOut / 1000), static_cast<long long>(t.judging / 1000),
          static_cast<long long>(t.rolloutActions / t.games));
      overlay.text(4, stage_.height - 122, where, kReadout);
    }
  }
  if (kWatchAtStart && !memory_.busiest().empty())
    overlay.text(4, stage_.height - 38, memory_.busiest().substr(0, kCharsPerLine), kReadout);
}

// While a view you opened holds the game (Show resources, another
// player's panel), the banner says so: PAUSED on a still grey band, as the
// pause itself shows (the user's: the Banner, like everything else). It
// comes in quickly as the view opens and goes as it closes, at the same
// time as the view's own way off (a second press of Show resources)
void ScreenPadd::drawHeldTag(Scene::Overlay &overlay) {
  const bool held =
      shows_.held(GameShows::Hold::Info) && flow_.screen() == ScreenFlow::Screen::Game;
  if (held != heldShown_) {
    heldShown_ = held;
    heldChangedAt_ = showsNow();
  }
  constexpr double kSecondsIn = 0.2, kSecondsOut = 0.35;
  const double since = showsNow() - heldChangedAt_;
  float shown = 0; // (0 gone, 1 there)
  if (held)
    shown = ScratchPadd::Motion::along(ScratchPadd::Motion::Curve::EaseOut,
                                       static_cast<float>(std::min(since / kSecondsIn, 1.0)));
  else if (since < kSecondsOut)
    shown = 1 - ScratchPadd::Motion::along(ScratchPadd::Motion::Curve::EaseIn,
                                           static_cast<float>(since / kSecondsOut));
  if (shown <= 0)
    return;
  // (going: the words slide off to the right as the band fades)
  const float middle = static_cast<float>(stage_.width) / 2;
  static const std::string kTitle = "PAUSED";
  static const std::string kNote = "close to go on";
  // (clear of Show resources' cards and another player's panel: on a
  // desktop's board, above them; on a console's screen, or a board with no
  // room above them, at its top while Show resources shows, the HUD giving
  // way, and on such a board at its top over a panel too, as big as the
  // other shows: in the band's own place it would be over it)
  const auto width = static_cast<float>(stage_.width), height = static_cast<float>(stage_.height);
  const bool panelOnABoard =
      !showsAsOnAConsole(stageLayout_) && shows_.others().showing(showsNow());
  std::optional<float> top;
  if (!hudGivesWayToHeldBand(stageLayout_, width, height) || shows_.cards().showing(showsNow()) ||
      panelOnABoard)
    top = heldBandTop(stageLayout_, width, height);
  drawBand(overlay,
           {.bandAlpha = shown,
            .wordsX = held ? middle : middle + (1 - shown) * middle,
            .title = kTitle,
            .note = kNote,
            .colour = {140, 146, 158}},
           top);
}

// Whose cards an info view shows: yours when playing, the turn's when
// watching
int ScreenPadd::infoPlayer(const State &state) const {
  return shows_.you() >= 0 ? shows_.you() : state.turn;
}

std::string ScreenPadd::winLine(const State &state) const {
  return shows_.names().winLine(state.winners.empty() ? std::vector<int>{state.winner}
                                                      : state.winners);
}

// The turn banner as it moves (ScratchPadd::Banner): a band softly in the player's
// colour with turquoise edges, the words sweeping through the middle
void ScreenPadd::drawBanner(Scene::Overlay &overlay) {
  // Paused: the banner still, in a neutral grey, rather than the turn's
  // (the user's: plainer to see than a word in the corner)
  // (only when paused by you, not held by a view or a discovery; its
  // own flag, as a hold's let go reaches the game a frame or two later)
  const bool pausedByYou =
      shows_.latest() && shows_.latest()->paused && !shows_.playing() && shows_.youPaused();
  if (flow_.screen() == ScreenFlow::Screen::Paused || pausedByYou) {
    static const std::string kTitle = "PAUSED";
    const std::string note =
        flow_.screen() == ScreenFlow::Screen::Paused ? "the menu is below" : "A to go on";
    drawBand(overlay, {.bandAlpha = 1,
                       .wordsX = static_cast<float>(stage_.width) / 2,
                       .title = kTitle,
                       .note = note,
                       .colour = {140, 146, 158}});
    return;
  }
  if (const auto look = shows_.banner().at(gameNow()))
    drawBand(overlay, *look);
}

// A banner's band and words, as `look` says (ScratchPadd::Banner::draw,
// in the game's colours), as much bigger on a desktop's board as it draws
// its words (desktopGrowth): the band, its title and its note together
void ScreenPadd::drawBand(Scene::Overlay &overlay, const ScratchPadd::Banner::Look &look,
                          std::optional<float> top) {
  const auto width = static_cast<float>(stage_.width), height = static_cast<float>(stage_.height);
  const float growth = desktopGrowth(stageLayout_, width, height);
  constexpr float kTitleScale = 2;
  ScratchPadd::Banner::draw(overlay, look,
                            {.screenWidth = width,
                             .screenHeight = height,
                             .scale = bannerScale(stageLayout_, width, height),
                             .accent = Palette::kAccent,
                             .titleScale = kTitleScale * growth,
                             .noteScale = growth,
                             .top = top});
}

// Your moves, under the scores: a window of the list round the cursor,
// the chosen one highlighted
void ScreenPadd::drawMoves(Scene::Overlay &overlay) {
  const auto &latest = shows_.latest();
  if (!latest)
    return;
  const std::vector<std::size_t> shown = movesShown();
  overlay.rectangle(0, 60, stage_.width, stage_.height - 76, {12, 18, 30, 210});
  const char *heading =
      selected_ ? "Your moves here (B: all moves)" : "Your moves (touch the board to narrow)";
  overlay.text(6, 64, heading, Palette::kHighlight);
  if (shown.empty()) {
    overlay.text(6, 80, "None here: touch elsewhere, or B for all", Palette::kSoftWords);
    return;
  }
  const auto kLines = static_cast<std::size_t>((stage_.height - 96) / kLineHeight);
  const std::size_t first = cursor_ >= kLines ? cursor_ - kLines + 1 : 0;
  for (std::size_t line = 0; line < kLines && first + line < shown.size(); ++line) {
    const std::size_t i = first + line;
    std::string text = (i == cursor_ ? "> " : "  ") + latest->moveText[shown[i]];
    if (text.size() > kCharsPerLine)
      text = text.substr(0, kCharsPerLine - 2) + "..";
    overlay.text(6, 78 + kLineHeight * static_cast<float>(line), text,
                 i == cursor_ ? Palette::kHighlight : Palette::kSoftWords);
  }
}

// The -watch builds: where each frame's time goes, once a second
void ScreenPadd::showProfile() {
  if (!kWatchAtStart)
    return;
  if (profile_.secondDone()) {
    char start[24];
    std::snprintf(start, sizeof start, "start %.1fs ", startSeconds_);
    profileLine_ = start + profile_.line();
    spdlog::info("frames: {}", profileLine_);
  }
  // (not over a view that fills the stage: its words would be lost)
  if (shows_.firstRoll().on() || shows_.others().showing(showsNow()) || shows_.dealt().on() ||
      shows_.discovery().moving(showsNow()) || shows_.homePay().moving(showsNow()))
    return;
#ifdef COSMIC_HEX_EFFECTS_METER
  drawEffectsMeter(renderer_->overlay());
  return;
#endif
  // (three lines where the stage's narrow)
  for (std::size_t from = 0, row = 0; from < profileLine_.size() && row < 4;
       from += kCharsPerLine, ++row)
    renderer_->overlay().text(4, stage_.height - 110 + 12 * static_cast<float>(row),
                              profileLine_.substr(from, kCharsPerLine), {240, 200, 120});
}

// The measuring build's readout, where the profile's lines go: whether the
// effects are on and what the last frame drew of them, then the board's
// frames' cost (FrameMeter: the last second's average and worst, and the
// worst since the effects were last turned on or off)
#ifdef COSMIC_HEX_EFFECTS_METER
void ScreenPadd::drawEffectsMeter(Scene::Overlay &overlay) {
  static constexpr Scene::Colour kOn{240, 200, 120}, kOff{150, 190, 240};
  char head[48];
#ifdef COSMIC_HEX_TABLE_EFFECTS
  const int shadows = shadowsDrawn_, motes = motesDrawn_;
#else
  const int shadows = 0, motes = 0;
#endif
  if (effectsHeldOff_)
    std::snprintf(head, sizeof head, "FX OFF (SELECT: on)");
  else
    std::snprintf(head, sizeof head, "FX ON %d shadows %d motes", shadows, motes);
  const Scene::Colour colour = effectsHeldOff_ ? kOff : kOn;
  overlay.text(4, stage_.height - 110, head, colour);
  if (!effectsMeter_.ready())
    return;
  const auto lines = effectsMeter_.lines();
  for (std::size_t row = 0; row < lines.size(); ++row)
    overlay.text(4, stage_.height - 98 + 12 * static_cast<float>(row), lines[row], colour);
}
#endif // COSMIC_HEX_EFFECTS_METER

// Close-ups: a picture shown big drawn into its slot
// (PlatformProfile::closeUpSize; PictureSlot: drawn only when it isn't
// there already), a band of rows at a time (PlatformProfile::
// closeUpBandRows: on a DS, so a 128-pixel picture never has to be in
// memory whole), each recipe read once
void ScreenPadd::closeUpTile(CosmicHex::Art::Face face) {
  closeUpTileInto(closeUps_.face, face, kThisPlatform.closeUpSize);
  if (const CosmicHex::Handheld::Discovery::Found *found = shows_.discovery().current())
    closeUpTileInto(closeUps_.back, found->faceDown, kThisPlatform.closeUpBackSize);
}

void ScreenPadd::closeUpTileInto(ScratchPadd::PictureSlot &slot, CosmicHex::Art::Face face,
                                 int size) {
  if (slot.showing(static_cast<int>(face)))
    return; // (drawn already)
  const auto recipe = ScratchPadd::TextureRecipe::read(CosmicHex::Art::recipeOf(face));
  if (!recipe)
    return;
  slot.show(
      made(renderer_), static_cast<int>(face),
      [&](int first, int rows) {
        return recipePixels(*recipe, size, size, kThisPlatform.recipeSmoothing, {first, rows});
      },
      kThisPlatform.closeUpBandRows);
}

// Each frame: what the pointer points at. While the game wants you to
// choose on the board (your move: placing at the start, where a build
// goes, a ship's moves) and nothing on the stage is moving (pieces,
// a banner, a show, a view over the board): where the D-pad's stepped to,
// else the ship touched, else what's been touched, else the place nearest
// the middle; otherwise nothing, and it fades away (the user's)
void ScreenPadd::updatePointer() {
  pointer_.aim(pointerCorner(), showsNow());
  // (the map draws the pointer too: again when it's moved)
  if (pointerCorner() != flatPointer_)
    touchDirty_ = true;
  if (tapPointer_ && pointerCorner())
    pointer_.tap(showsNow());
  tapPointer_ = false;
  // (the camera follows what you chose, and comes back when nothing is)
  const auto followed = followedCorner();
  const auto pointAt = [](const CosmicHex::Corner &place) {
    const Scene::Transform at = BoardPieces::pointerAt(place);
    return Scene::Vector3{at.m[0][3], at.m[1][3], at.m[2][3]};
  };
  // (not once the player's moved the view: until Home)
  if (!view_.moved())
    follow_.aim(followed ? std::optional(pointAt(*followed)) : std::nullopt, showsNow());
  // (a ship of yours picked to move, or where it's to go: the show camera
  // comes close to it, over a player's own look too)
  const bool shipPicked = followed && bottomScreen_ && bottomScreen_->selectedShip();
  shows_.pickShip(shipPicked ? std::optional(pointAt(*followed)) : std::nullopt);
}

// What the camera follows: the corner you chose (a move, a placement),
// else the ship you touched, else the corner you touched; not the pointer's
// own resting place near the middle
std::optional<CosmicHex::Corner> ScreenPadd::followedCorner() const {
  const auto &latest = shows_.latest();
  if (!pointerCorner() || !bottomScreen_ || !latest)
    return std::nullopt;
  if (bottomScreen_->placingBlockade())
    return bottomScreen_->chosenPlacement() ? pointerCorner() : std::nullopt;
  if (const auto chosen = bottomScreen_->chosenPlacement())
    if (const MoveSpot spot = spotOf(latest->state, *chosen); !spot.corners.empty())
      return spot.corners.back();
  if (const auto pointed = bottomScreen_->focusedPlace()) // (the D-pad's: a ship of yours)
    return pointed;
  const auto &ships = latest->state.ships;
  if (const auto ship = bottomScreen_->selectedShip();
      ship && *ship >= 0 && *ship < static_cast<int>(ships.size()))
    return ships[static_cast<std::size_t>(*ship)].corner;
  if (selected_)
    return selected_->corner;
  return std::nullopt;
}

std::optional<CosmicHex::Corner> ScreenPadd::pointerCorner() const {
  if (!shows_.playing() || !shows_.latest() || !shows_.latest()->yourMove || !bottomScreen_ ||
      flow_.screen() != ScreenFlow::Screen::Game)
    return std::nullopt;
  const std::vector<CosmicHex::Corner> places = bottomScreen_->placingCorners();
  const std::optional<int> ship = bottomScreen_->selectedShip();
  const std::optional<CosmicHex::Corner> pointed = bottomScreen_->focusedPlace();
  if (places.empty() && !ship && !selected_ && !bottomScreen_->placingBlockade() && !pointed)
    return std::nullopt; // (nothing to choose on the board, nothing touched)
  const double t = showsNow();
  const bool busy = shows_.showsPlaying() || shows_.banner().moving(gameNow()) ||
                    shows_.shownInfo() != BottomScreen::Info::None || shows_.cards().showing(t) ||
                    shows_.hand().moving(t) || shows_.pick().at(t);
  if (busy)
    return std::nullopt;
  // (the D-pad's: where it's stepped to)
  if (pointed)
    return pointed;
  // (the blockade: centred on the planet chosen, else on the first it can
  // go to; a tile's middle is corner -1)
  if (bottomScreen_->placingBlockade()) {
    const auto hexes = bottomScreen_->placingHexes();
    if (const auto chosen = bottomScreen_->chosenPlacement())
      return CosmicHex::Corner{
          shows_.latest()->state.planets[static_cast<std::size_t>(chosen->a)].hex, -1};
    if (!hexes.empty())
      return CosmicHex::Corner{hexes.front(), -1};
  }
  // (what you've chosen to place, or where a ship's to go: there, ahead
  // of the ship itself)
  if (const std::optional<CosmicHex::Action> chosen = bottomScreen_->chosenPlacement())
    if (const MoveSpot spot = spotOf(shows_.latest()->state, *chosen); !spot.corners.empty())
      return spot.corners.back();
  const auto &ships = shows_.latest()->state.ships;
  if (ship && *ship >= 0 && *ship < static_cast<int>(ships.size()))
    return ships[static_cast<std::size_t>(*ship)].corner;
  if (selected_) // (touched: there, marked or not)
    return selected_->corner;
  // (nothing touched yet: the place nearest the board's middle, in view)
  const auto fromMiddle = [](const CosmicHex::Corner &corner) {
    const Scene::Transform at = BoardPieces::onCorner(corner);
    return at.m[0][3] * at.m[0][3] + at.m[2][3] * at.m[2][3];
  };
  return *std::ranges::min_element(places, {}, fromMiddle);
}

// Whether anything on the stage moves now: the board coming down, the
// shows (GameShows::moving), the pointer and the camera, a view you opened
bool ScreenPadd::topMoving() const {
  if (flow_.screen() != ScreenFlow::Screen::Game || !shows_.latest() || descentStarted_)
    return true;
  if (pointer_.at(showsNow()) || follow_.moving(showsNow()))
    return true; // (the board's pointer turning, fading or gliding; the camera following)
  return shows_.moving() || shows_.shownInfo() != BottomScreen::Info::None;
}

// Whether the stage can hold its last frame (StillFrames: after something
// moved, one frame more, as its last drawn frame may still show a trace of
// it: a banner's band fading)
bool ScreenPadd::topIsStill() const {
  const bool changed =
      snapshots_ != drawnSnapshots_ || turn_ != drawnTurn_ || selected_ != drawnSelection_;
  if (!still_.canHold(topMoving(), changed))
    return false;
  return !kWatchAtStart || Clock::now() - drawnAt_ < std::chrono::seconds(1);
}

} // namespace CosmicHex::Handheld::App
