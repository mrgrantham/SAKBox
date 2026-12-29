// The stage's shows (GameShows), driven directly with snapshots on a clock
// of the test's own: the table held from the move that brings a show until
// it has shown, one show over the board at a time, the dice after the shows
// before them, banners queuing on one band, and B ending what animates but
// not what's still to come (the README's "Every show is seen whole"); and
// their sounds, each with its picture (the README's Sound)
#include <CosmicHex/Handheld/BoardButtons.hpp>
#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/BoardView.hpp>
#include <CosmicHex/Handheld/BottomScreen.hpp>
#include <CosmicHex/Handheld/DiceExits.hpp>
#include <CosmicHex/Handheld/GameShows.hpp>
#include <CosmicHex/Handheld/GameSoundSamples.hpp>
#include <CosmicHex/Handheld/Tips.hpp>
#include <CosmicHex/Handheld/WaitingWords.hpp>

#include "TestTables.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace CosmicHex;
using namespace CosmicHex::Handheld;
using Kind = Action::Kind;
using Hold = GameShows::Hold;

namespace {

constexpr double kFrame = 1.0 / 60;
constexpr std::uint64_t kSeed = 1;

// (playing: you in seat 0; else four bots)
PlayerNames namesOf(bool playing = false) {
  return PlayerNames::forGame(4, playing ? 0 : -1, "", kSeed);
}

// A game in its main part, `turn`'s turn, as the screens get it
State mainPart(int turn) {
  State state = newGame(4, agreedRules(boardR3(), 4));
  state.phase = Phase::Main;
  state.turn = turn;
  return state;
}

// The shows of a watched game, on the test's clock: each show logged, and
// each time the table is told to hold or go on kept
class Stage {
public:
  explicit Stage(bool playing = false) : shows(256, timeAt(0)), playing(playing) {
    shows.setLog(&log);
    sounds.setLog(&soundLog);
    shows.setSounds(&sounds);
    shows.setHooks(
        {.hold = [this](bool held) { holds.push_back(held); },
         .play = [this](const Action &move) { played.push_back(move); },
         .diceRolled = [this](int first, int second) { rolled.emplace_back(first, second); },
         .closeUpTile = {}});
    shows.startGame(playing, namesOf(playing), false);
  }
  // (its hooks hold on to it: it stays where it's made)
  Stage(const Stage &) = delete;
  Stage &operator=(const Stage &) = delete;

  // (playing, as your eyes see it: the table's snapshots are for the person
  // holding the console, you in seat 0)
  void arrive(TableSnapshot snapshot) {
    if (playing && snapshot.passTo < 0)
      snapshot.viewer = 0;
    shows.setNow(timeAt(now));
    shows.arrive(snapshot);
  }
  void frame() {
    now += kFrame;
    shows.setNow(timeAt(now));
    shows.frame();
  }
  void framesFor(double seconds) {
    for (const double end = now + seconds; now < end;)
      frame();
  }
  // The time on, before its next frame: when the app hears a touch or a
  // button, and a scripted player looks
  void betweenFrames() {
    now += kFrame / 2;
    shows.setNow(timeAt(now));
  }
  // Frames until `done` says so (at most `seconds`): whether it did
  bool framesUntil(const std::function<bool()> &done, double seconds = 20) {
    for (const double end = now + seconds; now < end; frame())
      if (done())
        return true;
    return done();
  }
  // The log's shows of `kind`, ended (every show still open closed first)
  std::vector<ShowLog::Entry> entries(ShowKind kind) {
    log.finish(now);
    std::vector<ShowLog::Entry> found;
    for (const ShowLog::Entry &entry : log.entries())
      if (entry.kind == kind)
        found.push_back(entry);
    return found;
  }

  // The sounds played, at what time (SoundLog), and those of one moment
  std::vector<SoundLog::Entry> heard(SoundMoment moment) const {
    std::vector<SoundLog::Entry> found;
    for (const SoundLog::Entry &entry : soundLog.entries())
      if (entry.moment == moment)
        found.push_back(entry);
    return found;
  }

  GameShows shows;
  ShowLog log;
  GameSounds sounds;
  SoundLog soundLog;
  std::vector<bool> holds;
  std::vector<Action> played;
  std::vector<std::pair<int, int>> rolled;
  double now = 0;
  bool playing;

private:
  static GameShows::RealClock::time_point timeAt(double seconds) {
    return GameShows::RealClock::time_point{} +
           std::chrono::duration_cast<GameShows::RealClock::duration>(
               std::chrono::duration<double>(seconds));
  }
};

const TableGame::Played kEnforcerPlayed{1, {Kind::PlayEnforcer}};
const TableGame::Played kHomePaysMinerals{
    1, {Kind::RollHomeDie, static_cast<int>(Resource::Minerals)}};

// How many shows over the board are moving now (a discovery, a home's pay
// out for the game, a card played)
int showsOverTheBoard(const GameShows &shows) {
  const double t = shows.showsNow();
  const bool home = shows.homePay().moving(t) && !shows.homePay().waitingForGame(t);
  return (shows.discovery().moving(t) ? 1 : 0) + (home ? 1 : 0) +
         (shows.cardPlay().moving(t) ? 1 : 0);
}

} // namespace

// A bot's turn told in a line as it ends: for a while (fading in and out),
// not for your own turn, nor held up by it (nothing holds the table)
TEST(GameShowsTest, ABotsTurnIsToldInALineAsItEnds) {
  Stage stage(true); // (you play seat 0)
  TableSnapshot snapshot = TestTables::snapshotWith(mainPart(2));
  stage.arrive(snapshot);
  stage.framesFor(0.2);
  EXPECT_FALSE(stage.shows.turnLine().has_value());
  snapshot.turns = {{.player = 1, .who = "Vega", .what = "built a ship"}};
  snapshot.turnsEnded = 1;
  stage.arrive(snapshot);
  ASSERT_TRUE(stage.shows.turnLine().has_value());
  EXPECT_EQ(stage.shows.turnLine()->turn->what, "built a ship");
  EXPECT_LT(stage.shows.turnLine()->shown, 1); // (fading in)
  EXPECT_FALSE(stage.shows.holding());
  stage.framesFor(kSecondsTurnLine / 2);
  ASSERT_TRUE(stage.shows.turnLine().has_value());
  EXPECT_EQ(stage.shows.turnLine()->shown, 1);
  // (the same count again: no new line)
  stage.arrive(snapshot);
  stage.framesFor(kSecondsTurnLine / 2 + 0.1);
  EXPECT_FALSE(stage.shows.turnLine().has_value());
  // (your own turn ended: no line)
  snapshot.turns.push_back({.player = 0, .who = "You", .what = "passed"});
  snapshot.turnsEnded = 2;
  stage.arrive(snapshot);
  EXPECT_FALSE(stage.shows.turnLine().has_value());
}

// The table is held the moment a move brings a show, before any frame of
// it, and let go once it has shown: told once each way
TEST(GameShowsTest, TheTableIsHeldFromTheMoveUntilItsShowHasShown) {
  Stage stage;
  stage.arrive(TestTables::snapshotWith(mainPart(1)));
  stage.framesFor(0.2);
  EXPECT_FALSE(stage.shows.holding());
  EXPECT_TRUE(stage.holds.empty());
  stage.arrive(TestTables::snapshotWith(mainPart(1), {kEnforcerPlayed}));
  EXPECT_TRUE(stage.shows.held(Hold::CardPlay)); // (at once: the table's next move waits)
  EXPECT_EQ(stage.holds, std::vector<bool>{true});
  const double heldFrom = stage.now;
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
  EXPECT_GE(stage.now - heldFrom, CardPlayShow::kSeconds);
  EXPECT_EQ(stage.holds, (std::vector<bool>{true, false}));
  const auto plays = stage.entries(ShowKind::CardPlay);
  ASSERT_EQ(plays.size(), 1u);
  EXPECT_EQ(plays[0].cut(), ShowLog::Cut::None);
}

// The board's pieces moving hold the table too, and your move made while
// they fly is sent once they've landed
TEST(GameShowsTest, YourMoveWaitsForThePiecesToLand) {
  Stage stage;
  State before = mainPart(1);
  before.ships = {Ship{1, Hex{}, false, Corner{{0, 0}, 0}}};
  State after = before;
  after.ships[0].corner = Corner{{1, 0}, 1};
  stage.arrive(TestTables::snapshotWith(before));
  stage.frame();
  stage.arrive(TestTables::snapshotWith(after));
  EXPECT_TRUE(stage.shows.piecesMoving());
  EXPECT_TRUE(stage.shows.held(Hold::Stage));
  stage.shows.play({Kind::EndTurn});
  EXPECT_TRUE(stage.played.empty()); // (not while they fly)
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.piecesMoving(); }));
  stage.frame();
  EXPECT_EQ(stage.played, std::vector<Action>{Action{Kind::EndTurn}});
  EXPECT_FALSE(stage.shows.holding());
  EXPECT_EQ(stage.holds, (std::vector<bool>{true, false}));
}

namespace {
// A ship of `player`'s moving from `from` to `to` (you're seat 0), the
// stage drawn each frame with the game's own camera
State shipAt(int turn, int player, Corner corner) {
  State state = mainPart(turn);
  state.ships = {Ship{player, Hex{}, false, corner}};
  return state;
}
void moveShip(Stage &stage, int player, Corner from, Corner to, bool first = true) {
  if (first) {
    stage.arrive(TestTables::snapshotWith(shipAt(player, player, from)));
    stage.frame();
  }
  stage.arrive(
      TestTables::snapshotWith(shipAt(player, player, to), {{player, {Kind::Move, 0, 1}}}));
}

// How near the show camera is (1: the game's own; CameraRig::kZoom: twice
// as close), drawn now over the game's camera
float nearnessDrawn(Stage &stage) {
  const ScratchPadd::Scene::Camera game = gameCamera(0);
  const ScratchPadd::Scene::Camera camera = stage.shows.boardCamera(game);
  return (game.eye - game.target).length() / (camera.eye - camera.target).length();
}

// Frames for `seconds`, the stage drawn each
void drawFor(Stage &stage, double seconds) {
  for (const double end = stage.now + seconds; stage.now < end; stage.frame())
    nearnessDrawn(stage);
}

// A ship's move watched: how long the board moves (the table held), and
// the nearest the camera came while it did
struct ShipMoveSeen {
  double seconds = 0;
  float nearest = 1;
};
ShipMoveSeen watchMove(Stage &stage, int player, CloseUps closeUps) {
  stage.shows.setCloseUps(closeUps);
  moveShip(stage, player, Corner{{0, 0}, 0}, Corner{{1, 0}, 1});
  ShipMoveSeen seen;
  const double from = stage.now;
  while (stage.shows.piecesMoving() && stage.now - from < 5) {
    seen.nearest = std::max(seen.nearest, nearnessDrawn(stage));
    stage.frame();
  }
  seen.seconds = stage.now - from;
  return seen;
}
} // namespace

// A ship's move made a moment (ShipCloseUp): with Zoom on everyone's, yours
// and a bot's alike come twice as close, the table held through the
// camera's way in, the flight and its beat; with Zoom on yours only, a
// bot's is the board's usual move; with Zoom off, every move is
TEST(GameShowsTest, AShipsMoveIsShownCloseUp) {
  for (const int player : {0, 1}) {
    Stage stage(true);
    const ShipMoveSeen seen = watchMove(stage, player, CloseUps::Everyone);
    EXPECT_NEAR(seen.nearest, CameraRig::kZoom, 0.1f) << player;
    EXPECT_GT(seen.seconds, ShipCloseUp::kLeastLead + ShipCloseUp::kFlight) << player;
    EXPECT_LT(seen.seconds, ShipCloseUp::closeUp(ShipCloseUp::kMostLead).boardMoving() + kFrame);
  }
  Stage yoursOnly(true), botsLeftOut(true), off(true);
  EXPECT_NEAR(watchMove(yoursOnly, 0, CloseUps::Yours).nearest, CameraRig::kZoom, 0.1f);
  const ShipMoveSeen bot = watchMove(botsLeftOut, 1, CloseUps::Yours);
  EXPECT_FLOAT_EQ(bot.nearest, 1);
  EXPECT_NEAR(bot.seconds, ShipCloseUp::none().boardMoving(), 2 * kFrame);
  const ShipMoveSeen yours = watchMove(off, 0, CloseUps::Off);
  EXPECT_FLOAT_EQ(yours.nearest, 1);
  EXPECT_NEAR(yours.seconds, ShipCloseUp::none().boardMoving(), 2 * kFrame);
}

namespace {
// The game with a planet turned over
State withAGasGiant(State state) {
  const auto hidden = std::ranges::find_if(
      state.planets, [](const Planet &planet) { return !planet.flipped && planet.homeOf < 0; });
  hidden->flipped = true;
  hidden->kind = PlanetKind::GasGiant;
  hidden->number = 6;
  return state;
}
} // namespace

// Salvage's choice waits for you with your home's pay queued behind its find
// (between devices a turn can go on before its home has paid): the pay isn't
// playing, however long the choice takes, so a player waiting for the shows
// to finish makes it (the scripted player waited for ever). It shows once
// the find has gone back
TEST(GameShowsTest, AHomesPayBehindSalvageDoesntHoldUpItsChoice) {
  Stage stage(true);
  State state = mainPart(0);
  stage.arrive(TestTables::snapshotWith(state));
  stage.frame();
  state.zone.front().flipped = true;
  state.zone.front().find = Find::Salvage;
  state.phase = Phase::Salvage;
  state.salvageLeft = state.settings.salvageResources;
  stage.arrive(TestTables::snapshotWith(
      state, {{0, {Kind::RollHomeDie, static_cast<int>(Resource::Minerals)}},
              {0, {Kind::RevealFind, static_cast<int>(Find::Salvage)}}}));
  ASSERT_TRUE(stage.framesUntil(
      [&] { return stage.shows.discovery().waitingForChoice(stage.shows.showsNow()); }));
  for (int i = 0; i < 60; ++i) {
    stage.betweenFrames();
    ASSERT_FALSE(stage.shows.showsPlaying()) << "at " << stage.now;
    ASSERT_FALSE(stage.shows.holding());
    stage.frame();
  }
  ASSERT_NE(stage.shows.homePay().current(), nullptr); // (still to come)
  // (the choice made: the find goes back, and the home pays)
  state.phase = Phase::Main;
  state.salvageLeft = 0;
  const Action take{Kind::TakeSalvage, static_cast<int>(Resource::Water)};
  stage.arrive(TestTables::snapshotWith(state, {{0, take}, {0, take}}));
  ASSERT_TRUE(
      stage.framesUntil([&] { return stage.shows.overBoard() == GameShows::OverBoard::HomePay; }));
  stage.betweenFrames();
  EXPECT_TRUE(stage.shows.showsPlaying());
}

// What a ship turned over waits for it to land, however it was moved and at
// every pace: a find never moves, nor has its close-up drawn, while the
// ship's own close-up plays, and starts as that ends, the table held right
// through; seen whole
TEST(GameShowsTest, AFindWaitsForItsShipToLand) {
  const Corner from{{0, 0}, 0}, to{{1, 0}, 1};
  for (const int player : {0, 1})
    for (const Animations pace : {Animations::Full, Animations::Quick})
      for (const Bots bots : {Bots::Normal, Bots::Quick}) {
        Stage stage(true);
        stage.shows.setCloseUps(CloseUps::Everyone);
        stage.shows.setAnimations(pace);
        stage.shows.setBots(bots);
        stage.arrive(TestTables::snapshotWith(shipAt(player, player, from)));
        stage.frame();
        const State found = withAGasGiant(shipAt(player, player, to));
        stage.arrive(TestTables::snapshotWith(found, {{player, {Kind::Move, 0, 1}}}));
        ASSERT_TRUE(stage.shows.closeUpPlaying());
        double landed = 0;
        ASSERT_TRUE(stage.framesUntil([&] {
          const bool moving = stage.shows.discovery().moving(stage.shows.showsNow());
          if (stage.shows.closeUpPlaying()) {
            EXPECT_FALSE(moving) << player << " at " << stage.now;
            landed = stage.now;
          }
          EXPECT_TRUE(stage.shows.holding()) << player << " at " << stage.now;
          return moving;
        }));
        EXPECT_LE(stage.now - landed, 3 * kFrame);
        ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
        const auto finds = stage.entries(ShowKind::Discovery);
        ASSERT_EQ(finds.size(), 1u);
        EXPECT_EQ(finds[0].cut(), ShowLog::Cut::None);
      }
}

// Between devices the host may go on before a find is done (paceCap): a
// ship moved under it flies the board's usual half second, no close-up
// coming in under the find
TEST(GameShowsTest, NoCloseUpUnderAFind) {
  Stage stage(true);
  stage.shows.setCloseUps(CloseUps::Everyone);
  const Corner from{{0, 0}, 0}, to{{1, 0}, 1};
  State state = shipAt(1, 1, from);
  stage.arrive(TestTables::snapshotWith(state));
  stage.frame();
  state = withAGasGiant(state);
  stage.arrive(TestTables::snapshotWith(state));
  ASSERT_TRUE(
      stage.framesUntil([&] { return stage.shows.discovery().moving(stage.shows.showsNow()); }));
  state.ships[0].corner = to;
  stage.arrive(TestTables::snapshotWith(state, {{1, {Kind::Move, 0, 1}}}));
  EXPECT_TRUE(stage.shows.piecesMoving());
  EXPECT_FALSE(stage.shows.closeUpPlaying());
}

// After the ship lands the camera stays close for about a second (for the
// next move, or a ship to pick), then eases back to the game's own camera
// within its limits, the table going on meanwhile
TEST(GameShowsTest, TheCameraStaysCloseThenEasesBack) {
  Stage stage(true);
  stage.shows.setCloseUps(CloseUps::Everyone);
  moveShip(stage, 0, Corner{{0, 0}, 0}, Corner{{1, 0}, 1});
  ASSERT_TRUE(stage.framesUntil([&] {
    nearnessDrawn(stage);
    return stage.shows.sinceLanded() >= 0;
  }));
  const double landed = stage.now;
  while (stage.now - landed < GameShows::kSecondsHeldClose - 0.1) {
    EXPECT_GT(nearnessDrawn(stage), CameraRig::kZoom * 0.95f);
    stage.frame();
  }
  EXPECT_FALSE(stage.shows.piecesMoving()); // (the table's gone on)
  float last = nearnessDrawn(stage), mostZoom = 0;
  ASSERT_TRUE(stage.framesUntil([&] {
    const float now = nearnessDrawn(stage);
    mostZoom = std::max(mostZoom, static_cast<float>(std::log(last / now) / kFrame));
    last = now;
    return !stage.shows.camera().away();
  }));
  EXPECT_LT(stage.now - landed, GameShows::kSecondsHeldClose + 3);
  EXPECT_LE(mostZoom, CameraRig::kMostZoom * 1.02f);
  EXPECT_FLOAT_EQ(nearnessDrawn(stage), 1);
}

// Two moves in a turn: the second, while the camera's still close, slides
// there still close (no zooming out and in between), and its way in is
// shorter, the camera already near
TEST(GameShowsTest, ASecondMoveSlidesThereStillClose) {
  Stage stage(true);
  stage.shows.setCloseUps(CloseUps::Everyone);
  moveShip(stage, 0, Corner{{0, 0}, 0}, Corner{{1, 0}, 1});
  const double first = stage.now;
  ASSERT_TRUE(stage.framesUntil([&] {
    nearnessDrawn(stage);
    return !stage.shows.piecesMoving();
  }));
  const double firstSeconds = stage.now - first;
  moveShip(stage, 0, Corner{{1, 0}, 1}, Corner{{1, -1}, 3}, false);
  float least = CameraRig::kZoom;
  const double from = stage.now;
  ASSERT_TRUE(stage.framesUntil([&] {
    least = std::min(least, nearnessDrawn(stage));
    return !stage.shows.piecesMoving();
  }));
  EXPECT_GT(least, CameraRig::kZoom * 0.9f);
  EXPECT_LT(stage.now - from, firstSeconds - 0.2);
}

// A touch, a click or a key during a close-up: the pieces where they were
// going and the table let go at once, and the camera eases back from where
// it is (no snap, no hold), within its limits
TEST(GameShowsTest, AnInputEndsAShipsCloseUp) {
  Stage stage(true);
  stage.shows.setCloseUps(CloseUps::Everyone);
  moveShip(stage, 0, Corner{{0, 0}, 0}, Corner{{1, 0}, 1});
  stage.framesUntil([&] { return nearnessDrawn(stage) > 1.5f; });
  const float before = nearnessDrawn(stage);
  EXPECT_TRUE(stage.shows.closeUpPlaying());
  EXPECT_TRUE(stage.shows.endCloseUp());
  EXPECT_FALSE(stage.shows.piecesMoving());
  EXPECT_FALSE(stage.shows.closeUpPlaying());
  EXPECT_FALSE(stage.shows.endCloseUp()); // (nothing to end)
  stage.frame();
  EXPECT_FALSE(stage.shows.holding());
  EXPECT_NEAR(nearnessDrawn(stage), before, 0.05f); // (from where it was)
  ASSERT_TRUE(stage.framesUntil([&] {
    nearnessDrawn(stage);
    return !stage.shows.camera().away();
  }));
  EXPECT_LT(stage.now, 4); // (straight back: not held a second first)
}

// A ship of yours picked to move: the camera comes close to it, not as low
// as for a flight; put down, it eases back. Not while watching, nor with
// Zoom off
TEST(GameShowsTest, PickingAShipComesCloseToIt) {
  Stage stage(true);
  stage.arrive(TestTables::snapshotWith(shipAt(0, 0, Corner{{0, 0}, 0})));
  const ScratchPadd::Scene::Vector3 ship{1.5f, 0, -1};
  stage.shows.pickShip(ship);
  drawFor(stage, 3);
  EXPECT_NEAR(nearnessDrawn(stage), CameraRig::kZoom, 0.02f);
  EXPECT_NEAR((stage.shows.camera().lookingAt() - ship).length(), 0, 0.02f);
  EXPECT_NEAR(stage.shows.camera().tilt(), 0, 1e-3f);
  stage.shows.pickShip(std::nullopt);
  ASSERT_TRUE(stage.framesUntil([&] {
    nearnessDrawn(stage);
    return !stage.shows.camera().away();
  }));
  stage.shows.setCloseUps(CloseUps::Off);
  stage.shows.pickShip(ship);
  drawFor(stage, 1);
  EXPECT_FLOAT_EQ(nearnessDrawn(stage), 1);
  Stage watching(false);
  watching.shows.pickShip(ship);
  drawFor(watching, 1);
  EXPECT_FLOAT_EQ(nearnessDrawn(watching), 1);
}

// Bots on Quick: their ships take off at once (no way in: watching them
// close adds no waiting), the camera catching up as they fly; Normal waits
// for the camera
TEST(GameShowsTest, QuickBotsHaveNoWayIn) {
  for (const Bots bots : {Bots::Normal, Bots::Quick}) {
    Stage stage(true);
    stage.shows.setBots(bots);
    stage.shows.setCloseUps(CloseUps::Everyone);
    moveShip(stage, 1, Corner{{0, 0}, 0}, Corner{{1, 0}, 1});
    stage.frame();
    if (bots == Bots::Quick) {
      EXPECT_GT(stage.shows.motionThrough(), 0);
    } else {
      EXPECT_FLOAT_EQ(stage.shows.motionThrough(), 0);
    }
    ASSERT_TRUE(stage.framesUntil([&] {
      nearnessDrawn(stage);
      return stage.shows.camera().nearness() > 1.2f;
    }));
  }
}

// Animations Off: no close-up, the camera never leaves the game's own
TEST(GameShowsTest, NoCloseUpWithAnimationsOff) {
  Stage stage(true);
  stage.shows.setAnimations(Animations::Off);
  stage.shows.setCloseUps(CloseUps::Everyone);
  moveShip(stage, 0, Corner{{0, 0}, 0}, Corner{{1, 0}, 1});
  for (int i = 0; i < 60; ++i) {
    EXPECT_FLOAT_EQ(nearnessDrawn(stage), 1);
    stage.frame();
  }
  EXPECT_FALSE(stage.shows.camera().away());
}

// A turn's banner and the card played with it: the card waits for the
// banner, and the table is held through both as one hold
TEST(GameShowsTest, ABannerAndTheShowAfterItAreOneHold) {
  Stage stage;
  stage.arrive(TestTables::snapshotWith(mainPart(1)));
  stage.frame();
  stage.arrive(TestTables::snapshotWith(mainPart(2), {kEnforcerPlayed}));
  EXPECT_TRUE(stage.shows.banner().moving(stage.shows.gameNow()));
  EXPECT_TRUE(stage.shows.held(Hold::Stage));
  EXPECT_TRUE(stage.shows.held(Hold::CardPlay));
  bool cardSeen = false;
  ASSERT_TRUE(stage.framesUntil([&] {
    if (stage.shows.cardPlay().moving(stage.shows.showsNow())) {
      cardSeen = true;
      EXPECT_FALSE(stage.shows.banner().showing(stage.shows.gameNow())) << "at " << stage.now;
    }
    return !stage.shows.holding();
  }));
  EXPECT_TRUE(cardSeen);
  EXPECT_EQ(stage.holds, (std::vector<bool>{true, false}));
  const auto banners = stage.entries(ShowKind::Banner);
  const auto plays = stage.entries(ShowKind::CardPlay);
  ASSERT_EQ(banners.size(), 1u);
  ASSERT_EQ(plays.size(), 1u);
  EXPECT_EQ(banners[0].cut(), ShowLog::Cut::None);
  EXPECT_EQ(plays[0].cut(), ShowLog::Cut::None);
}

// Restart in the middle of a game's shows, paused: the next game starts
// clean (no show, banner, hold or pause of the last one carried over), and
// its own first show is held and seen whole, as a first game's is
TEST(GameShowsTest, RestartStartsTheNextGameClean) {
  Stage stage;
  stage.arrive(TestTables::snapshotWith(mainPart(1)));
  stage.frame();
  stage.arrive(TestTables::snapshotWith(mainPart(2), {kEnforcerPlayed, kHomePaysMinerals}));
  stage.framesFor(0.5);
  stage.shows.togglePaused();
  ASSERT_TRUE(stage.shows.holding());
  ASSERT_TRUE(stage.shows.cardPlay().current() != nullptr);
  ASSERT_TRUE(stage.shows.homePay().current() != nullptr);
  stage.shows.stopGame();
  stage.shows.startGame(false, namesOf(), false);
  EXPECT_FALSE(stage.shows.holding());
  EXPECT_FALSE(stage.shows.showsPlaying());
  EXPECT_EQ(stage.shows.cardPlay().current(), nullptr);
  EXPECT_EQ(stage.shows.homePay().current(), nullptr);
  EXPECT_FALSE(stage.shows.banner().moving(stage.shows.gameNow()));
  EXPECT_EQ(stage.shows.overBoard(), GameShows::OverBoard::Hud);
  // (the next game's first move: its card held and played whole)
  stage.arrive(TestTables::snapshotWith(mainPart(1)));
  stage.frame();
  EXPECT_FALSE(stage.shows.holding());
  stage.arrive(TestTables::snapshotWith(mainPart(1), {kEnforcerPlayed}));
  EXPECT_TRUE(stage.shows.held(Hold::CardPlay));
  const double heldFrom = stage.now;
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
  EXPECT_GE(stage.now - heldFrom, CardPlayShow::kSeconds);
  const auto plays = stage.entries(ShowKind::CardPlay);
  ASSERT_FALSE(plays.empty());
  EXPECT_EQ(plays.back().cut(), ShowLog::Cut::None);
}

// A game between devices left just after your first roll, and another whose
// first comes after as many moves, its seed the same: Roll asks for that one
// too (taken for the last game's, thrown already, it did nothing for good)
TEST(GameShowsTest, TheNextGamesRollIsItsOwn) {
  Stage stage(true);
  State yourRoll = mainPart(0);
  yourRoll.phase = Phase::RollDraw;
  TableSnapshot waiting = TestTables::snapshotWith(yourRoll);
  waiting.hostRolls = waiting.waitingForDice = true;
  waiting.diceSeed = 7;
  for (const std::size_t game : {1u, 2u}) {
    stage.arrive(waiting);
    EXPECT_TRUE(stage.shows.yourRollWaits()) << "game " << game;
    stage.shows.askRoll();
    EXPECT_TRUE(stage.framesUntil([&] { return stage.played.size() == game; })) << "game " << game;
    stage.shows.stopGame();
    stage.shows.startGame(true, namesOf(true), false);
  }
}

// A view left open (Show resources) isn't the next game's: it stayed open
// over it, the table not held as it is for one you open
TEST(GameShowsTest, AViewLeftOpenIsntTheNextGames) {
  Stage stage(true);
  BottomScreen screen(256, 192);
  stage.shows.setBottomScreen(&screen);
  stage.arrive(TestTables::snapshotWith(mainPart(1)));
  stage.frame();
  screen.tap(10, 10, std::nullopt); // (Show resources)
  stage.frame();
  ASSERT_TRUE(stage.shows.held(Hold::Info));
  stage.shows.stopGame();
  stage.shows.startGame(true, namesOf(true), false);
  stage.arrive(TestTables::snapshotWith(mainPart(1)));
  stage.framesFor(3);
  EXPECT_EQ(screen.info(), BottomScreen::Info::None);
  EXPECT_FALSE(stage.shows.cards().showing(stage.shows.showsNow()));
}

// A game under way joined again (TableSnapshot::underWay): the board comes
// down and is looked at as at any start, nothing else shown under it, and
// what comes meanwhile waits; then whose turn it is, never who goes first, nor
// the last turn before they came as one just ended
TEST(GameShowsTest, AGameUnderWayGoesOnFromHowItIs) {
  Stage stage(true);
  stage.shows.startGame(true, namesOf(true), true);
  TableSnapshot asItIs = TestTables::snapshotWith(mainPart(1));
  asItIs.underWay = true;
  asItIs.firstRoll = {.first = 0, .rounds = {{6, 5, 4, 3}}, .ordersEveryone = true};
  asItIs.turnsEnded = 40;
  asItIs.turns = {{.player = 0}};
  stage.arrive(asItIs);
  const auto quiet = [&] {
    const GameShows &shows = stage.shows;
    EXPECT_FALSE(shows.firstRoll().on());
    EXPECT_FALSE(shows.banner().showing(shows.gameNow()));
    EXPECT_FALSE(shows.turnLine().has_value());
    EXPECT_EQ(shows.overBoard(), GameShows::OverBoard::Hud);
  };
  stage.framesFor(0.5);
  quiet();
  // (their home pays as the board still comes down)
  TableSnapshot next = asItIs;
  next.state.turn = 2;
  next.turnsEnded = 41;
  next.turns = {{.player = 1}};
  next.played = {{1, {Kind::EndTurn}}, {2, kHomePaysMinerals.action}};
  stage.arrive(next);
  for (int i = 0; i < 40; ++i) {
    stage.frame();
    EXPECT_FALSE(stage.shows.banner().showing(stage.shows.gameNow()));
    EXPECT_EQ(stage.shows.overBoard(), GameShows::OverBoard::Hud);
  }
  EXPECT_TRUE(stage.shows.held(Hold::Start));
  stage.shows.boardDown();
  const double downAt = stage.now;
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.held(Hold::Start); }, 5));
  EXPECT_NEAR(stage.now - downAt, kSecondsLookingAtBoard, 0.1);
  stage.frame();
  EXPECT_FALSE(stage.shows.firstRoll().on());
  ASSERT_TRUE(stage.shows.banner().showing(stage.shows.gameNow()));
  EXPECT_EQ(stage.shows.banner().at(stage.shows.gameNow())->title,
            namesOf(true).upperOf(2) + "'S TURN");
  // (then the pay, whole, and the table let go: told so, it counts them in)
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
  const auto pays = stage.entries(ShowKind::HomePay);
  ASSERT_EQ(pays.size(), 1u);
  EXPECT_NEAR(pays[0].seenSeconds, HomePayShow::kBots.seconds(1), 3 * kFrame);
  ASSERT_FALSE(stage.holds.empty());
  EXPECT_FALSE(stage.holds.back());
}

// ...and a view opened as the board comes down (Show resources) doesn't keep
// the others waiting: the table hears these screens are in the game once the
// board's been looked at, and only then that the view holds it, as it would
// any time (they were never counted back till it was closed)
TEST(GameShowsTest, AViewOpenedAsTheBoardComesDownIsntWaitedFor) {
  Stage stage(true);
  BottomScreen screen(256, 192);
  stage.shows.setBottomScreen(&screen);
  stage.shows.startGame(true, namesOf(true), true);
  TableSnapshot asItIs = TestTables::snapshotWith(mainPart(1));
  asItIs.underWay = true;
  stage.arrive(asItIs);
  stage.frame();
  screen.tap(10, 10, std::nullopt);
  stage.frame();
  ASSERT_EQ(screen.info(), BottomScreen::Info::Resources);
  stage.shows.boardDown();
  stage.holds.clear();
  stage.framesFor(kSecondsLookingAtBoard + 0.5);
  EXPECT_EQ(screen.info(), BottomScreen::Info::Resources);
  EXPECT_EQ(stage.holds, (std::vector<bool>{false, true}));
  EXPECT_TRUE(stage.shows.held(Hold::Info));
  screen.tap(10, 10, std::nullopt);
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
}

// The pause menu opened while the board still comes down: the board's down
// behind it, and once it closes the game goes on as it would have, one on this
// device to who goes first, one between devices to whose turn it is (the
// board down unheard under the menu, the game stayed held for good)
TEST(GameShowsTest, PausingAsTheBoardComesDownOnlyPutsItOff) {
  for (const bool underWay : {false, true}) {
    Stage stage(true);
    stage.shows.startGame(true, namesOf(true), true);
    TableSnapshot first = TestTables::snapshotWith(mainPart(1));
    first.underWay = underWay;
    first.firstRoll = {.first = 0, .rounds = {{6, 5, 4, 3}}, .ordersEveryone = true};
    stage.arrive(first);
    stage.framesFor(0.3);
    stage.shows.setInGame(false);
    stage.shows.holdFor(Hold::Menu, true);
    stage.framesFor(0.5);
    stage.shows.boardDown();
    stage.framesFor(2 * kSecondsLookingAtBoard);
    EXPECT_TRUE(stage.shows.held(Hold::Start));
    EXPECT_FALSE(stage.shows.firstRoll().on());
    stage.shows.setInGame(true);
    stage.shows.holdFor(Hold::Menu, false);
    stage.frame();
    EXPECT_EQ(stage.shows.firstRoll().on(), !underWay);
    EXPECT_TRUE(stage.framesUntil([&] { return !stage.shows.held(Hold::Start); }, 20)) << underWay;
  }
}

// ...in the placing, whose place it is; in the final round, its music; and
// the pause menu opened as the board's looked at only puts it off
TEST(GameShowsTest, AGameUnderWayIsInWhateverItsPart) {
  const auto joined = [](State state) {
    TableSnapshot snapshot = TestTables::snapshotWith(std::move(state));
    snapshot.underWay = true;
    snapshot.firstRoll = {.first = 0, .rounds = {{6, 5, 4, 3}}, .ordersEveryone = true};
    return snapshot;
  };
  const auto titleOnceIn = [](Stage &stage) {
    stage.shows.boardDown();
    stage.framesFor(0.5);
    stage.shows.setInGame(false); // (the pause menu)
    stage.shows.holdFor(Hold::Menu, true);
    stage.framesFor(kSecondsLookingAtBoard);
    stage.shows.setInGame(true);
    stage.shows.holdFor(Hold::Menu, false);
    EXPECT_TRUE(stage.framesUntil([&] { return !stage.shows.held(Hold::Start); }, 3));
    stage.frame();
    const auto look = stage.shows.banner().at(stage.shows.gameNow());
    return look ? look->title : std::string("(no banner)");
  };
  State placing = mainPart(3);
  placing.phase = Phase::PlaceShip;
  State last = mainPart(1);
  last.finalRound = true;
  const std::string three = namesOf(true).upperOf(3), one = namesOf(true).upperOf(1);
  for (const auto &[state, title] :
       {std::pair{placing, three + " PLACES A SHIP"}, std::pair{last, one + "'S LAST TURN"}}) {
    Stage stage(true);
    stage.shows.startGame(true, namesOf(true), true);
    stage.arrive(joined(state));
    EXPECT_EQ(titleOnceIn(stage), title);
  }
}

// A home's pay that comes while a card played has the stage waits its turn:
// never two shows over the board at once, each seen whole, in the order
// they came
TEST(GameShowsTest, ShowsTakeTheStageInTurn) {
  Stage stage;
  stage.arrive(TestTables::snapshotWith(mainPart(1)));
  stage.frame();
  stage.arrive(TestTables::snapshotWith(mainPart(1), {kEnforcerPlayed}));
  stage.framesFor(0.3);
  stage.arrive(TestTables::snapshotWith(mainPart(1), {kHomePaysMinerals}));
  EXPECT_TRUE(stage.shows.held(Hold::HomePay)); // (held for it already, still to come)
  std::optional<double> cardLastMoved, homeFirstMoved;
  ASSERT_TRUE(stage.framesUntil([&] {
    EXPECT_LE(showsOverTheBoard(stage.shows), 1) << "at " << stage.now;
    const double t = stage.shows.showsNow();
    if (stage.shows.cardPlay().moving(t))
      cardLastMoved = stage.now;
    if (stage.shows.homePay().moving(t) && !homeFirstMoved)
      homeFirstMoved = stage.now;
    return !stage.shows.holding();
  }));
  ASSERT_TRUE(cardLastMoved && homeFirstMoved);
  EXPECT_GT(*homeFirstMoved, *cardLastMoved);
  const auto plays = stage.entries(ShowKind::CardPlay);
  const auto pays = stage.entries(ShowKind::HomePay);
  ASSERT_EQ(plays.size(), 1u);
  ASSERT_EQ(pays.size(), 1u);
  EXPECT_EQ(plays[0].cut(), ShowLog::Cut::None);
  EXPECT_EQ(pays[0].cut(), ShowLog::Cut::None);
}

// The dice wait for the shows before them, a card played and a home's pay
// still to come after it, and are thrown once both have shown
TEST(GameShowsTest, TheDiceWaitForTheShowsBeforeThem) {
  Stage stage;
  stage.arrive(TestTables::snapshotWith(mainPart(1)));
  stage.frame();
  TableSnapshot rolling =
      TestTables::snapshotWith(mainPart(1), {kEnforcerPlayed, kHomePaysMinerals});
  rolling.waitingForDice = true;
  rolling.diceSeed = 7;
  stage.arrive(rolling);
  ASSERT_TRUE(stage.framesUntil([&] {
    const bool showsBefore =
        stage.shows.cardPlay().current() != nullptr || stage.shows.homePay().current() != nullptr;
    if (showsBefore) {
      EXPECT_TRUE(stage.shows.roll().idle()) << "the dice thrown under a show, at " << stage.now;
    }
    return !stage.shows.roll().idle();
  }));
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.rolled.empty(); }));
  EXPECT_EQ(stage.rolled.size(), 1u);
  for (const int face : {stage.rolled[0].first, stage.rolled[0].second}) {
    EXPECT_GE(face, 1);
    EXPECT_LE(face, 6);
  }
}

// A state in a game between devices, the host throwing the dice
// (TableSnapshot::hostRolls)
TableSnapshot fromTheHost(State state, std::vector<TableGame::Played> played = {}) {
  TableSnapshot snapshot = TestTables::snapshotWith(std::move(state), std::move(played));
  snapshot.hostRolls = true;
  return snapshot;
}
// Your roll to come in one: `played` what your turn's start brought,
// `roll` which of the game's rolls it is
TableSnapshot yourRollFromTheHost(std::vector<TableGame::Played> played = {},
                                  std::uint64_t roll = 7) {
  State state = mainPart(0);
  state.phase = Phase::RollDraw;
  TableSnapshot snapshot = fromTheHost(std::move(state), std::move(played));
  snapshot.waitingForDice = true;
  snapshot.diceSeed = roll;
  return snapshot;
}
const TableGame::Played kTurnBeforeEnded{3, {Kind::EndTurn}};
const TableGame::Played kYourHomePays{0, {Kind::RollHomeDie, static_cast<int>(Resource::Minerals)}};

// Between devices, your Roll waits for your turn's banner and your home's
// pay before the host is asked, as on one device; pressed before then it's
// kept, and asked for once, by itself. Asked at once, the turn ran on under
// its own banner, and its dice were often never seen
TEST(GameShowsTest, BetweenDevicesYourRollWaitsForYourTurnsShows) {
  for (const bool homePays : {true, false}) {
    Stage stage(true);
    stage.arrive(TestTables::snapshotWith(mainPart(3)));
    stage.frame();
    std::vector<TableGame::Played> played{kTurnBeforeEnded};
    if (homePays)
      played.push_back(kYourHomePays);
    stage.arrive(yourRollFromTheHost(played));
    const double turnFrom = stage.now;
    ASSERT_TRUE(stage.shows.yourRollWaits());
    stage.shows.askRoll(); // (at once, under the banner)
    ASSERT_TRUE(stage.framesUntil([&] { return !stage.played.empty(); })) << homePays;
    EXPECT_FALSE(stage.shows.banner().showing(stage.shows.gameNow())) << homePays;
    EXPECT_EQ(stage.shows.homePay().current(), nullptr);
    EXPECT_GE(stage.now - turnFrom,
              ScratchPadd::Banner::seconds() + (homePays ? HomePayShow::kYours.seconds(1) : 0.0));
    EXPECT_FALSE(stage.shows.yourRollWaits()); // (asked: not to be asked again)
    stage.framesFor(5);
    ASSERT_EQ(stage.played.size(), 1u) << homePays;
    EXPECT_EQ(stage.played[0].kind, Kind::Roll);
    // (the host's roll come: its dice go out at once, nothing left before them)
    TableSnapshot rolled = TestTables::snapshotWith(mainPart(0), {{0, {Kind::Roll, 2, 3}}});
    rolled.hostRolls = true;
    stage.arrive(rolled);
    stage.frame();
    EXPECT_FALSE(stage.shows.roll().idle()) << homePays;
  }
}

// The same with the shows hurried: B, Quick and Off ask sooner, still once
TEST(GameShowsTest, BetweenDevicesHurriedShowsAskForYourRollSooner) {
  const auto secondsToAsk = [](Animations animations, bool skips) {
    Stage stage(true);
    stage.shows.setAnimations(animations);
    stage.arrive(TestTables::snapshotWith(mainPart(3)));
    stage.frame();
    stage.arrive(yourRollFromTheHost({kTurnBeforeEnded, kYourHomePays}));
    const double turnFrom = stage.now;
    stage.shows.askRoll();
    EXPECT_TRUE(stage.framesUntil([&] {
      if (skips && stage.shows.skippable())
        stage.shows.skip(true);
      return !stage.played.empty();
    }));
    const double asked = stage.now - turnFrom;
    stage.framesFor(5);
    EXPECT_EQ(stage.played.size(), 1u);
    return asked;
  };
  const double full = secondsToAsk(Animations::Full, false);
  EXPECT_LT(secondsToAsk(Animations::Quick, false), full * 0.6);
  EXPECT_LT(secondsToAsk(Animations::Full, true), 1);
  EXPECT_LT(secondsToAsk(Animations::Off, false), 1);
}

// A screen behind: the roll before yours still to show is thrown and seen,
// then your turn's banner, before yours is asked for
TEST(GameShowsTest, BetweenDevicesTheRollBeforeYoursIsSeenFirst) {
  Stage stage(true);
  stage.arrive(fromTheHost(mainPart(2)));
  stage.frame();
  stage.arrive(fromTheHost(mainPart(3))); // (their banner still sweeping)
  TableSnapshot theirs = TestTables::snapshotWith(mainPart(3), {{3, {Kind::Roll, 4, 5}}});
  theirs.hostRolls = true;
  stage.arrive(theirs);
  stage.frame();
  stage.arrive(yourRollFromTheHost({kTurnBeforeEnded}));
  EXPECT_FALSE(stage.shows.yourRollWaits()); // (your turn's still to come here)
  bool theirsSeen = false, yourBanner = false;
  ASSERT_TRUE(stage.framesUntil(
      [&] {
        if (stage.shows.yourRollWaits())
          stage.shows.askRoll();
        theirsSeen = theirsSeen || !stage.shows.roll().idle();
        yourBanner = yourBanner || (theirsSeen && stage.shows.roll().idle() &&
                                    stage.shows.banner().showing(stage.shows.gameNow()));
        return !stage.played.empty();
      },
      30));
  EXPECT_TRUE(theirsSeen);
  EXPECT_TRUE(yourBanner);
}

namespace {
// The host's roll of `first` and `second` by the player in seat `turn`, as it
// comes: what it paid in it already, the moves told in words
TableSnapshot hostsRoll(int turn, int first, int second) {
  State paid = mainPart(turn);
  paid.player[0].resources[0] += 2;
  TableSnapshot snapshot = fromTheHost(std::move(paid), {{turn, {Kind::Roll, first, second}}});
  snapshot.lastMoves = {"Roll: " + std::to_string(first) + " + " + std::to_string(second)};
  return snapshot;
}
// ...the next moves in that turn, no roll among them
TableSnapshot then(TableSnapshot snapshot, std::vector<TableGame::Played> played,
                   std::string words) {
  snapshot.played = std::move(played);
  snapshot.lastMoves.push_back(std::move(words));
  return snapshot;
}
// Whether the roll's number has been shown (on its badge till it went)
bool numberSeen(const GameShows &shows) {
  const RollDice::Stage stage = shows.roll().stage();
  return stage == RollDice::Stage::Going || stage == RollDice::Stage::Idle;
}
} // namespace

// Between devices the host throws the dice, so the game's gone on past a roll
// before they're thrown here: nothing here says what it was till its number
// has been shown (the state every part of the screens draws from, the last
// move's words, the pay, the sound of the result), and the host is held
// meanwhile, so it doesn't run ahead
TEST(GameShowsTest, BetweenDevicesNothingTellsARollBeforeItsNumber) {
  for (const Animations pace : {Animations::Full, Animations::Quick, Animations::Off}) {
    Stage stage(true);
    stage.shows.setAnimations(pace);
    BottomScreen screen(256, 192);
    stage.shows.setBottomScreen(&screen);
    TableSnapshot before = fromTheHost(mainPart(3));
    before.lastMoves = {"Their turn"};
    stage.arrive(before);
    stage.frame();
    stage.arrive(hostsRoll(3, 4, 5));
    bool thrown = false;
    ASSERT_TRUE(stage.framesUntil([&] {
      thrown = thrown || !stage.shows.roll().idle();
      if (thrown && numberSeen(stage.shows))
        return true;
      EXPECT_EQ(stage.shows.latest()->lastMoves, before.lastMoves) << "at " << stage.now;
      EXPECT_EQ(stage.shows.latest()->state.player[0].resources, before.state.player[0].resources)
          << "at " << stage.now;
      EXPECT_FALSE(stage.shows.rollPay().waiting()) << "at " << stage.now;
      EXPECT_FALSE(stage.shows.hand().queued()) << "at " << stage.now;
      EXPECT_TRUE(stage.shows.holding()) << "at " << stage.now;
      if (stage.shows.roll().stage() != RollDice::Stage::Showing) {
        EXPECT_TRUE(stage.heard(SoundMoment::RollResult).empty()) << "at " << stage.now;
      }
      return false;
    }));
    EXPECT_EQ(stage.shows.latest()->lastMoves.back(), "Roll: 4 + 5");
    EXPECT_EQ(stage.shows.roll().rolled(), (std::pair{4, 5}));
    EXPECT_EQ(stage.heard(SoundMoment::RollResult).size(), 1u);
    EXPECT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
  }
}

// ...and what comes behind it waits too, in order: an offer to you made as
// the dice roll, a card played, and the next roll, its own dice thrown for it
// once the first's turn has shown
TEST(GameShowsTest, BetweenDevicesWhatComesBehindARollWaitsForItsNumber) {
  Stage stage(true);
  BottomScreen screen(256, 192);
  stage.shows.setBottomScreen(&screen);
  stage.arrive(fromTheHost(mainPart(3)));
  stage.frame();
  const TableSnapshot first = hostsRoll(3, 4, 5);
  stage.arrive(first);
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.roll().idle(); }));
  stage.arrive(then(first, {{3, {Kind::PlayEnforcer}}}, "Played the Enforcer"));
  TableSnapshot ended = fromTheHost(mainPart(1), {{3, {Kind::EndTurn}}});
  ended.lastMoves = {"Ended their turn"};
  stage.arrive(ended);
  stage.arrive(hostsRoll(1, 6, 1));
  // (the first's number, then the card, whole; then the next turn's banner and
  // its dice, on its own faces)
  std::vector<std::pair<int, int>> numbers;
  std::optional<double> cardAt, bannerAt;
  ASSERT_TRUE(stage.framesUntil(
      [&] {
        const GameShows &shows = stage.shows;
        const RollDice &roll = shows.roll();
        if (roll.stage() == RollDice::Stage::Showing &&
            (numbers.empty() || numbers.back() != roll.rolled()))
          numbers.push_back(roll.rolled());
        const bool card = shows.cardPlay().moving(shows.showsNow());
        if (card && !cardAt)
          cardAt = stage.now;
        if (shows.banner().showing(shows.gameNow()) && !bannerAt && numbers.size() == 1)
          bannerAt = stage.now;
        if (card || (cardAt && !bannerAt)) {
          EXPECT_EQ(numbers.size(), 1u) << "at " << stage.now;
          EXPECT_TRUE(roll.idle()) << "at " << stage.now;
        }
        return numbers.size() == 2 && !shows.holding();
      },
      40));
  EXPECT_EQ(numbers, (std::vector<std::pair<int, int>>{{4, 5}, {6, 1}}));
  ASSERT_TRUE(cardAt && bannerAt);
  EXPECT_GT(*bannerAt, *cardAt);
  EXPECT_EQ(stage.shows.latest()->state.turn, 1);
  for (const ShowKind kind : {ShowKind::Dice, ShowKind::CardPlay, ShowKind::Banner})
    for (const ShowLog::Entry &entry : stage.entries(kind))
      EXPECT_EQ(entry.cut(), ShowLog::Cut::None) << nameOf(kind) << " at " << entry.startedAt;
}

// An offer to you made as the dice roll: its trade screen comes down once
// the number's been shown, not over the roll
TEST(GameShowsTest, BetweenDevicesAnOfferWaitsForTheRollsNumber) {
  Stage stage(true);
  BottomScreen screen(256, 192);
  screen.setNames(namesOf(true));
  stage.shows.setBottomScreen(&screen);
  const State offered = TestTables::offeredToYou();
  State rolling = offered;
  rolling.phase = Phase::RollDraw;
  stage.arrive(fromTheHost(rolling));
  stage.frame();
  TableSnapshot roll = fromTheHost(offered, {{offered.turn, {Kind::Roll, 2, 3}}});
  roll.state.phase = Phase::Main;
  stage.arrive(roll);
  TableSnapshot offer = fromTheHost(offered);
  offer.yourMove = true;
  offer.moves = personMovesIn(offered);
  stage.arrive(offer);
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.roll().idle(); }));
  ASSERT_TRUE(stage.framesUntil([&] {
    EXPECT_NE(screen.mode(), BottomScreen::Mode::Trade) << "at " << stage.now;
    return numberSeen(stage.shows);
  }));
  EXPECT_TRUE(stage.framesUntil([&] { return screen.mode() == BottomScreen::Mode::Trade; }));
}

// A bot rolling for you, your device back after a while away: ROLL THE DICE
// goes, and its dice are thrown (they waited for the words, which held until
// you rolled)
TEST(GameShowsTest, BetweenDevicesARollMadeForYouTakesThePromptAway) {
  Stage stage(true);
  BottomScreen screen(256, 192);
  stage.shows.setBottomScreen(&screen);
  stage.arrive(TestTables::snapshotWith(mainPart(3)));
  stage.frame();
  stage.arrive(yourRollFromTheHost({kTurnBeforeEnded}));
  ASSERT_TRUE(
      stage.framesUntil([&] { return stage.shows.banner().waiting(stage.shows.gameNow()); }));
  ASSERT_NE(screen.buttonAt(BoardButtons::Button::Roll), std::nullopt);
  stage.arrive(hostsRoll(0, 2, 6));
  EXPECT_EQ(screen.buttonAt(BoardButtons::Button::Roll), std::nullopt);
  EXPECT_FALSE(stage.shows.yourRollWaits());
  ASSERT_TRUE(
      stage.framesUntil([&] { return stage.shows.roll().stage() == RollDice::Stage::Showing; }));
  EXPECT_EQ(stage.shows.roll().rolled(), (std::pair{2, 6}));
  EXPECT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
  EXPECT_TRUE(stage.played.empty());
}

// A game under way joined again as a roll comes: the board as it was comes
// down, whose turn it is, then the dice and their number, and only then what
// they paid; and one made while the device was away again shows after what came
// before it
TEST(GameShowsTest, BetweenDevicesARollAsYouComeBackIsShown) {
  Stage stage(true);
  stage.shows.startGame(true, namesOf(true), true);
  TableSnapshot asItIs = fromTheHost(mainPart(3));
  asItIs.underWay = true;
  asItIs.lastMoves = {"Their turn"};
  stage.arrive(asItIs);
  stage.framesFor(0.3);
  TableSnapshot rolled = hostsRoll(3, 3, 1);
  rolled.underWay = true;
  stage.arrive(rolled);
  stage.framesFor(0.3);
  EXPECT_TRUE(stage.shows.roll().idle());
  EXPECT_EQ(stage.shows.latest()->lastMoves, asItIs.lastMoves);
  stage.shows.boardDown();
  bool banner = false;
  ASSERT_TRUE(stage.framesUntil([&] {
    banner = banner || stage.shows.banner().showing(stage.shows.gameNow());
    return stage.shows.roll().stage() == RollDice::Stage::Showing;
  }));
  EXPECT_TRUE(banner);
  EXPECT_EQ(stage.shows.roll().rolled(), (std::pair{3, 1}));
  EXPECT_EQ(stage.shows.latest()->lastMoves, asItIs.lastMoves);
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
  EXPECT_EQ(stage.shows.latest()->lastMoves, rolled.lastMoves);
  // (the end of their turn and your home's pay, then the roll made for you, at
  // once)
  TableSnapshot missed = fromTheHost(mainPart(0), {kTurnBeforeEnded, kYourHomePays});
  missed.lastMoves = {"Your home pays"};
  stage.arrive(missed);
  stage.arrive(hostsRoll(0, 5, 5));
  bool homePay = false;
  ASSERT_TRUE(stage.framesUntil([&] {
    homePay = homePay || stage.shows.homePay().current() != nullptr;
    EXPECT_NE(stage.shows.latest()->lastMoves.back(), "Roll: 5 + 5") << "at " << stage.now;
    return stage.shows.roll().stage() == RollDice::Stage::Showing;
  }));
  EXPECT_TRUE(homePay);
  EXPECT_EQ(stage.shows.roll().rolled(), (std::pair{5, 5}));
  EXPECT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
}

// The first state screens have is taken at once, whatever's in it: a roll in it
// has no game before it to be thrown over
TEST(GameShowsTest, BetweenDevicesTheFirstStateIsTakenAtOnce) {
  Stage stage(true);
  stage.arrive(hostsRoll(3, 4, 5));
  ASSERT_TRUE(stage.shows.latest().has_value());
  EXPECT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
}

// An app opened between a salvage's picks, one of them made before it was
// there: its cards show and go, and the next roll's dice are thrown
TEST(GameShowsTest, BetweenDevicesASalvageJoinedPartWayEnds) {
  Stage stage(true);
  stage.shows.startGame(true, namesOf(true), true);
  State salvaging = mainPart(1);
  salvaging.phase = Phase::Salvage;
  salvaging.salvageLeft = salvaging.settings.salvageResources - 1;
  ASSERT_EQ(salvaging.salvageLeft, 1);
  TableSnapshot asItIs = fromTheHost(salvaging);
  asItIs.underWay = true;
  stage.arrive(asItIs);
  stage.shows.boardDown();
  stage.framesFor(3);
  stage.arrive(fromTheHost(mainPart(1), {{1, {Kind::TakeSalvage, 0}}}));
  stage.arrive(fromTheHost(mainPart(2), {{1, {Kind::EndTurn}}}));
  stage.arrive(hostsRoll(2, 4, 3));
  EXPECT_TRUE(
      stage.framesUntil([&] { return stage.shows.roll().stage() == RollDice::Stage::Showing; }));
  EXPECT_FALSE(stage.shows.salvage().on());
}

// All a device back after a while missed can come in one state, a roll among it
// and the turn after stopped at a choice, taken while an earlier roll's still
// to show: the choice's answer, kept behind it, is taken as the home's die
// waits for it. (Its dice were to be thrown once that pay had shown, and what
// was kept waited for the dice: the device never moved again, and at its
// person's turn nor did the game)
TEST(GameShowsTest, BetweenDevicesAnAnswerBehindARollMissedIsTaken) {
  Stage stage(true);
  stage.arrive(fromTheHost(mainPart(3)));
  stage.frame();
  stage.arrive(hostsRoll(3, 4, 5));
  State choosing = mainPart(2);
  choosing.phase = Phase::HomeIncome;
  stage.arrive(fromTheHost(choosing, {{3, {Kind::EndTurn}},
                                      {1, {Kind::Roll, 6, 1}},
                                      {1, {Kind::EndTurn}},
                                      {2, {Kind::RollHomeDie, kResources}}}));
  State chosen = mainPart(2);
  chosen.phase = Phase::RollDraw;
  stage.arrive(fromTheHost(chosen, {{2, {Kind::ChooseHome, 0}}}));
  EXPECT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }, 60));
  EXPECT_EQ(stage.shows.latest()->state.phase, Phase::RollDraw);
  EXPECT_EQ(stage.shows.homePay().current(), nullptr);
}

// A roll pressed for and kept, then thrown for you (a bot standing in while
// your device was away): the press was for that roll, not your next
TEST(GameShowsTest, BetweenDevicesAPressIsForTheRollThatWaited) {
  Stage stage(true);
  stage.arrive(TestTables::snapshotWith(mainPart(3)));
  stage.frame();
  stage.arrive(yourRollFromTheHost({kTurnBeforeEnded, kYourHomePays}));
  stage.shows.askRoll();
  stage.frame();
  TableSnapshot rolled = TestTables::snapshotWith(mainPart(3), {{0, {Kind::Roll, 2, 3}}});
  rolled.hostRolls = true;
  stage.arrive(rolled);
  stage.framesFor(20);
  stage.arrive(yourRollFromTheHost({kTurnBeforeEnded}, 40));
  stage.framesFor(20);
  EXPECT_TRUE(stage.played.empty());
  EXPECT_TRUE(stage.shows.yourRollWaits());
  EXPECT_TRUE(stage.shows.banner().waiting(stage.shows.gameNow())); // (ROLL THE DICE)
  stage.shows.askRoll();
  EXPECT_TRUE(stage.framesUntil([&] { return !stage.played.empty(); }, 1));
}

namespace {
// A table between devices, you in seat 0: Ada and Lee on devices of their own,
// and a bot
PlayerNames namesAcrossDevices() {
  return PlayerNames::ofTable(4, {"James", "Vega", "Ada", "Lee"}, {true, false, true, true}, 0);
}
constexpr int kAda = 2, kLee = 3;
constexpr std::uint8_t bitOf(int player) { return static_cast<std::uint8_t>(1u << player); }
// ...waiting for `players`
TableSnapshot waitingFor(TableSnapshot snapshot, std::uint8_t players) {
  snapshot.waitingFor = players;
  snapshot.played.clear();
  return snapshot;
}
bool sameColour(ScratchPadd::Scene::Colour a, ScratchPadd::Scene::Colour b) {
  return a.r == b.r && a.g == b.g && a.b == b.b;
}
} // namespace

// The game waiting for someone away says so, in their colour, and goes on
// saying it till they're back, however long: your Roll's prompt gives way to
// it, and comes back after. (Nothing said so: on your turn ROLL THE DICE went
// and the board sat bare)
TEST(GameShowsTest, TheGameSaysWhomItWaitsFor) {
  Stage stage(true);
  stage.shows.startGame(true, namesAcrossDevices(), false);
  const auto look = [&] { return stage.shows.banner().at(stage.shows.gameNow()); };
  const TableSnapshot yourRoll = yourRollFromTheHost();
  stage.arrive(yourRoll);
  ASSERT_TRUE(stage.framesUntil([&] { return look() && look()->title == "ROLL THE DICE"; }));
  stage.framesFor(1);
  stage.arrive(waitingFor(yourRoll, bitOf(kAda)));
  ASSERT_TRUE(stage.framesUntil([&] { return look() && look()->title == "WAITING FOR ADA"; }, 2));
  EXPECT_TRUE(sameColour(look()->colour, BoardColours::ofPlayer(kAda)));
  EXPECT_EQ(look()->note, "the game goes on once they're back");
  for (int i = 0; i < 60 * 60; ++i) {
    stage.frame();
    ASSERT_TRUE(look()) << "at " << stage.now;
    ASSERT_EQ(look()->title, "WAITING FOR ADA") << "at " << stage.now;
  }
  EXPECT_FALSE(stage.shows.moving()); // (nothing to draw again meanwhile)
  EXPECT_FALSE(stage.shows.holding());
  stage.arrive(yourRoll);
  ASSERT_TRUE(stage.framesUntil([&] { return look() && look()->title == "ROLL THE DICE"; }, 2));
  EXPECT_TRUE(sameColour(look()->colour, BoardColours::ofPlayer(0)));
  EXPECT_TRUE(stage.shows.yourRollWaits());
}

// ...and a Roll pressed while it waits isn't lost: thrown once they're back,
// without another press
TEST(GameShowsTest, ARollPressedWhileTheGameWaitsIsThrownAfter) {
  Stage stage(true);
  stage.shows.startGame(true, namesAcrossDevices(), false);
  const TableSnapshot yourRoll = yourRollFromTheHost();
  stage.arrive(waitingFor(yourRoll, bitOf(kAda)));
  stage.framesFor(3);
  ASSERT_TRUE(stage.shows.yourRollWaits());
  stage.shows.askRoll();
  stage.framesFor(10);
  EXPECT_TRUE(stage.played.empty());
  ASSERT_TRUE(stage.shows.banner().waiting(stage.shows.gameNow()));
  EXPECT_EQ(stage.shows.banner().at(stage.shows.gameNow())->title, "WAITING FOR ADA");
  stage.arrive(yourRoll);
  EXPECT_TRUE(stage.framesUntil([&] { return !stage.played.empty(); }, 2));
  stage.framesFor(5);
  ASSERT_EQ(stage.played.size(), 1u);
  EXPECT_EQ(stage.played[0].kind, Kind::Roll);
}

// Several away at once: how many, their names under it, on a grey band; said
// afresh as one comes back or a bot takes over
TEST(GameShowsTest, SeveralAwayAreNamedTogether) {
  Stage stage(true);
  stage.shows.startGame(true, namesAcrossDevices(), false);
  const auto look = [&] { return stage.shows.banner().at(stage.shows.gameNow()); };
  TableSnapshot theirs = TestTables::snapshotWith(mainPart(1));
  theirs.botAfterSeconds = 60;
  stage.arrive(waitingFor(theirs, static_cast<std::uint8_t>(bitOf(kAda) | bitOf(kLee))));
  ASSERT_TRUE(
      stage.framesUntil([&] { return look() && look()->title == "WAITING FOR 2 PLAYERS"; }));
  EXPECT_EQ(look()->note, "Ada and Lee");
  EXPECT_FALSE(sameColour(look()->colour, BoardColours::ofPlayer(kAda)));
  EXPECT_FALSE(sameColour(look()->colour, BoardColours::ofPlayer(kLee)));
  stage.framesFor(2);
  stage.arrive(waitingFor(theirs, bitOf(kLee)));
  ASSERT_TRUE(stage.framesUntil([&] { return look() && look()->title == "WAITING FOR LEE"; }, 2));
  EXPECT_EQ(look()->note, "a bot plays for them after 1 min");
  EXPECT_TRUE(sameColour(look()->colour, BoardColours::ofPlayer(kLee)));
  theirs.botsFor = bitOf(kLee);
  stage.arrive(theirs);
  EXPECT_TRUE(stage.framesUntil([&] { return !look(); }, 2));
  stage.framesFor(3);
  EXPECT_FALSE(look());
}

// The words wait for what's still to show, as every banner does: the shows of
// the moves before they went, whole
TEST(GameShowsTest, WhomItWaitsForIsSaidOnceTheShowsHaveShown) {
  Stage stage(true);
  stage.shows.startGame(true, namesAcrossDevices(), false);
  stage.arrive(TestTables::snapshotWith(mainPart(1)));
  stage.frame();
  TableSnapshot playedACard = TestTables::snapshotWith(mainPart(1), {kEnforcerPlayed});
  playedACard.waitingFor = bitOf(kAda);
  stage.arrive(playedACard);
  ASSERT_TRUE(stage.framesUntil([&] {
    const bool said = stage.shows.banner().showing(stage.shows.gameNow());
    if (said) {
      EXPECT_FALSE(stage.shows.showsPlaying()) << "at " << stage.now;
    }
    return said;
  }));
  EXPECT_EQ(stage.shows.banner().at(stage.shows.gameNow())->title, "WAITING FOR ADA");
  const auto plays = stage.entries(ShowKind::CardPlay);
  ASSERT_EQ(plays.size(), 1u);
  EXPECT_EQ(plays[0].cut(), ShowLog::Cut::None);
  EXPECT_NEAR(plays[0].seenSeconds, CardPlayShow::kSeconds, 3 * kFrame);
}

// What comes as they're back waits for the words to go, then shows whole: the
// next turn's banner, on a band of its own; and it says a bot plays for them,
// when one does
TEST(GameShowsTest, TheNextTurnsBannerFollowsTheWords) {
  Stage stage(true);
  stage.shows.startGame(true, namesAcrossDevices(), false);
  const auto look = [&] { return stage.shows.banner().at(stage.shows.gameNow()); };
  stage.arrive(waitingFor(TestTables::snapshotWith(mainPart(1)), bitOf(kAda)));
  ASSERT_TRUE(stage.framesUntil([&] { return look().has_value(); }));
  stage.framesFor(3);
  TableSnapshot next = TestTables::snapshotWith(mainPart(kAda), {{1, {Kind::EndTurn}}});
  next.botsFor = bitOf(kAda);
  stage.arrive(next);
  bool leaving = false;
  ASSERT_TRUE(stage.framesUntil(
      [&] {
        leaving = leaving || (look() && look()->title == "WAITING FOR ADA" && look()->wordsX < 100);
        return look() && look()->title == "ADA'S TURN";
      },
      3));
  EXPECT_TRUE(leaving); // (off to the side, not cut)
  EXPECT_EQ(look()->note, "a bot plays for them");
  const double from = stage.now;
  ASSERT_TRUE(stage.framesUntil([&] { return !look(); }));
  EXPECT_GT(stage.now - from, ScratchPadd::Banner::kWordsIn + ScratchPadd::Banner::kHold);
}

// The words fit a 3DS's top screen, its 400 pixels, whoever's away and however
// long their names (a 3DS's owner's has 10 letters at most, and one more
// called the same is told apart: Lobby)
TEST(GameShowsTest, WhomItWaitsForFitsA3dssScreen) {
  using ScratchPadd::Scene::Overlay;
  const PlayerNames names = PlayerNames::ofTable(
      4, {"Maximilian", "Christophe", "Wilhelmina", "WWilhelmin 2"}, {true, true, true, true}, 0);
  for (std::uint8_t away = 2; away < 16; away = static_cast<std::uint8_t>(away + 2))
    for (const int botAfter : {0, 30, 120}) {
      const WaitingWords words = waitingWords(away, botAfter, names);
      EXPECT_LE(Overlay::textWidth(words.title, 2), 396) << words.title;
      EXPECT_LE(Overlay::textWidth(words.note, 1), 396) << words.note;
      EXPECT_FALSE(words.title.empty());
    }
}

// A card played while the dice are out waits for them to go: thrown, they're
// seen until they've gone
TEST(GameShowsTest, AShowWaitsForTheDiceOut) {
  Stage stage;
  stage.arrive(TestTables::snapshotWith(mainPart(1)));
  stage.frame();
  TableSnapshot rolling = TestTables::snapshotWith(mainPart(1));
  rolling.waitingForDice = true;
  rolling.diceSeed = 7;
  stage.arrive(rolling);
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.roll().idle(); }));
  stage.arrive(TestTables::snapshotWith(mainPart(1), {kEnforcerPlayed}));
  bool cardSeen = false;
  ASSERT_TRUE(stage.framesUntil([&] {
    const bool card = stage.shows.cardPlay().moving(stage.shows.showsNow());
    if (card) {
      EXPECT_TRUE(stage.shows.roll().idle()) << "a card played over the dice, at " << stage.now;
    }
    cardSeen = cardSeen || card;
    return cardSeen && !stage.shows.holding();
  }));
  EXPECT_EQ(stage.rolled.size(), 1u);
}

// A banner while another sweeps waits its turn: the first never cut short,
// gone off the screen, a moment with none (kSecondsBetweenBanners), then
// the second on its own band (it ran straight on from the first, "YOUR
// SHIP'S FIRST MOVE" into "ALTAIR'S TURN"); the table held through both as
// one hold
TEST(GameShowsTest, ABannerWhileAnotherSweepsWaitsItsTurn) {
  Stage stage;
  const PlayerNames names = namesOf();
  stage.arrive(TestTables::snapshotWith(mainPart(1)));
  stage.frame();
  stage.arrive(TestTables::snapshotWith(mainPart(2)));
  const auto bandStarted = stage.shows.banner().startedAt();
  ASSERT_TRUE(bandStarted.has_value());
  stage.framesFor(1);
  stage.arrive(TestTables::snapshotWith(mainPart(3)));
  EXPECT_EQ(stage.shows.banner().startedAt(), bandStarted); // (the first still sweeping)
  // The first's words held their full time, none a moment, then the second's
  std::vector<std::string> titles;
  double lastSeen = 0, gap = 0;
  ASSERT_TRUE(stage.framesUntil([&] {
    const double g = stage.shows.gameNow();
    if (const auto look = stage.shows.banner().at(g)) {
      if (titles.empty() || titles.back() != look->title) {
        if (!titles.empty())
          gap = g - lastSeen;
        titles.push_back(look->title);
      }
      lastSeen = g;
    }
    return !stage.shows.holding();
  }));
  EXPECT_EQ(titles,
            (std::vector<std::string>{names.upperOf(2) + "'S TURN", names.upperOf(3) + "'S TURN"}));
  EXPECT_GE(gap, GameShows::kSecondsBetweenBanners - kFrame);
  EXPECT_LT(gap, GameShows::kSecondsBetweenBanners + 2 * kFrame);
  EXPECT_GE(stage.now - *bandStarted, 2 * ScratchPadd::Banner::kHold);
  EXPECT_EQ(stage.holds, (std::vector<bool>{true, false}));
  const auto banners = stage.entries(ShowKind::Banner);
  ASSERT_EQ(banners.size(), 2u);
  EXPECT_NE(banners[0].startedAt, banners[1].startedAt); // (each its own band)
  for (const ShowLog::Entry &entry : banners)
    EXPECT_EQ(entry.cut(), ShowLog::Cut::None);
}

// Three banners at once come one after another, in order, each after the
// one before has gone and its gap
TEST(GameShowsTest, BannersQueuedComeInOrder) {
  Stage stage;
  const PlayerNames names = namesOf();
  stage.arrive(TestTables::snapshotWith(mainPart(1)));
  stage.frame();
  stage.arrive(TestTables::snapshotWith(mainPart(2)));
  stage.arrive(TestTables::snapshotWith(mainPart(3)));
  stage.arrive(TestTables::snapshotWith(mainPart(0)));
  std::vector<std::string> titles;
  ASSERT_TRUE(stage.framesUntil([&] {
    if (const auto look = stage.shows.banner().at(stage.shows.gameNow()))
      if (titles.empty() || titles.back() != look->title)
        titles.push_back(look->title);
    return !stage.shows.holding();
  }));
  ASSERT_GE(titles.size(), 3u);
  EXPECT_EQ(titles[0], names.upperOf(2) + "'S TURN");
  EXPECT_EQ(titles[1], names.upperOf(3) + "'S TURN");
  EXPECT_EQ(titles[2], names.upperOf(0) + "'S TURN");
  const auto banners = stage.entries(ShowKind::Banner);
  ASSERT_GE(banners.size(), 3u);
  for (std::size_t i = 1; i < 3; ++i)
    EXPECT_GE(banners[i].startedAt,
              banners[i - 1].endedAt + GameShows::kSecondsBetweenBanners - kFrame - 1e-6);
}

// A banner that comes while a show plays waits for it (drawn under it, it
// swept by unseen), the table held meanwhile
TEST(GameShowsTest, ABannerWhileAShowPlaysWaitsForIt) {
  Stage stage;
  stage.arrive(TestTables::snapshotWith(mainPart(1)));
  stage.frame();
  stage.arrive(TestTables::snapshotWith(mainPart(1), {kEnforcerPlayed}));
  stage.framesFor(0.5);
  ASSERT_TRUE(stage.shows.cardPlay().moving(stage.shows.showsNow()));
  stage.arrive(TestTables::snapshotWith(mainPart(2)));
  EXPECT_FALSE(stage.shows.banner().showing(stage.shows.gameNow()));
  EXPECT_TRUE(stage.shows.held(Hold::Stage)); // (a banner waiting holds the table too)
  ASSERT_TRUE(stage.framesUntil([&] {
    if (stage.shows.cardPlay().moving(stage.shows.showsNow())) {
      EXPECT_FALSE(stage.shows.banner().showing(stage.shows.gameNow()));
    }
    return !stage.shows.holding();
  }));
  const auto plays = stage.entries(ShowKind::CardPlay);
  const auto banners = stage.entries(ShowKind::Banner);
  ASSERT_EQ(plays.size(), 1u);
  ASSERT_EQ(banners.size(), 1u);
  EXPECT_GE(banners[0].startedAt, plays[0].endedAt - kFrame);
  EXPECT_EQ(plays[0].cut(), ShowLog::Cut::None);
  EXPECT_EQ(banners[0].cut(), ShowLog::Cut::None);
}

// The next turn's banner waits for the last roll's dice to go: a bot's roll
// lands on faces the table knows, so its turn can end before they've
// settled (the next turn's banner swept in over them, the roll coming up
// under its words)
TEST(GameShowsTest, ABannerWaitsForTheDiceOut) {
  Stage stage;
  stage.arrive(TestTables::snapshotWith(mainPart(1)));
  stage.frame();
  TableSnapshot rolling = TestTables::snapshotWith(mainPart(1));
  rolling.waitingForDice = true;
  rolling.diceSeed = 7;
  stage.arrive(rolling);
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.roll().idle(); }));
  stage.arrive(TestTables::snapshotWith(mainPart(2)));
  EXPECT_FALSE(stage.shows.banner().showing(stage.shows.gameNow()));
  EXPECT_TRUE(stage.shows.held(Hold::Stage)); // (a banner waiting holds the table too)
  bool bannerSeen = false;
  ASSERT_TRUE(stage.framesUntil([&] {
    const bool banner = stage.shows.banner().showing(stage.shows.gameNow());
    if (banner) {
      EXPECT_TRUE(stage.shows.roll().idle()) << "the banner over the dice, at " << stage.now;
    }
    bannerSeen = bannerSeen || banner;
    return bannerSeen && !stage.shows.holding();
  }));
  EXPECT_EQ(stage.rolled.size(), 1u);
}

// B ends what's animating, not what's to come: the turn's banner skipped,
// the home's pay waiting for it starts afresh after, seen whole
TEST(GameShowsTest, SkipEndsWhatAnimatesNotWhatsToCome) {
  Stage stage;
  stage.arrive(TestTables::snapshotWith(mainPart(1)));
  stage.frame();
  stage.arrive(TestTables::snapshotWith(mainPart(2), {kHomePaysMinerals}));
  stage.framesFor(0.5);
  ASSERT_TRUE(stage.shows.skippable());
  ASSERT_FALSE(stage.shows.homePay().moving(stage.shows.showsNow())); // (behind the banner)
  stage.shows.skip(true);
  EXPECT_FALSE(stage.shows.banner().moving(stage.shows.gameNow()));
  ASSERT_NE(stage.shows.homePay().current(), nullptr); // (still to come, not skipped)
  EXPECT_GE(stage.shows.homePay().outAt(), stage.shows.showsNow());
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
  const auto banners = stage.entries(ShowKind::Banner);
  const auto pays = stage.entries(ShowKind::HomePay);
  ASSERT_EQ(banners.size(), 1u);
  ASSERT_EQ(pays.size(), 1u);
  EXPECT_EQ(banners[0].cut(), ShowLog::Cut::SkipPressed);
  EXPECT_EQ(pays[0].cut(), ShowLog::Cut::None);
  EXPECT_GE(pays[0].movingSeconds, HomePayShow::kBots.seconds(1) - 2 * kFrame);
}

// Another card played, queued behind the one B skipped, is still to come:
// it starts afresh after it, seen whole
TEST(GameShowsTest, SkipLeavesTheNextCardPlayedToCome) {
  Stage stage;
  stage.arrive(TestTables::snapshotWith(mainPart(1)));
  stage.frame();
  const TableGame::Played cartel{2, {Kind::PlayCartel}};
  stage.arrive(TestTables::snapshotWith(mainPart(1), {kEnforcerPlayed, cartel}));
  stage.framesFor(0.5);
  stage.shows.skip(true);
  stage.frame();
  ASSERT_NE(stage.shows.cardPlay().current(), nullptr);
  EXPECT_EQ(stage.shows.cardPlay().current()->player, 2);
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
  const auto plays = stage.entries(ShowKind::CardPlay);
  ASSERT_EQ(plays.size(), 2u);
  EXPECT_EQ(plays[0].cut(), ShowLog::Cut::SkipPressed);
  EXPECT_GE(plays[1].seenSeconds, CardPlayShow::kSeconds - 2 * kFrame);
  EXPECT_EQ(plays[1].lateBy, 0);
}

// The log: the next card played, starting in the frame after B ended the
// one before, is a show of its own, played whole, not the skipped one moved
// on in place (it was logged "skip pressed", as though the player had
// skipped it too)
TEST(GameShowsTest, TheNextCardPlayedAfterBIsLoggedAsPlayed) {
  Stage stage;
  stage.arrive(TestTables::snapshotWith(mainPart(1)));
  stage.frame();
  const TableGame::Played cartel{2, {Kind::PlayCartel}};
  stage.arrive(TestTables::snapshotWith(mainPart(1), {kEnforcerPlayed, cartel}));
  stage.framesFor(0.5);
  stage.shows.skip(true);
  stage.frame(); // (the next one starts in this frame)
  ASSERT_TRUE(stage.shows.cardPlay().moving(stage.shows.showsNow()));
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
  const auto plays = stage.entries(ShowKind::CardPlay);
  ASSERT_EQ(plays.size(), 2u);
  EXPECT_EQ(plays[0].cut(), ShowLog::Cut::SkipPressed);
  EXPECT_EQ(plays[1].cut(), ShowLog::Cut::None);
  EXPECT_FALSE(plays[1].skipPressed);
}

// ...while a banner B moves on to the prompt it waits for is the same show,
// skipped in place (its prompt's words already in, not a new one late)
TEST(GameShowsTest, ABannerMovedOnToItsPromptByBIsLoggedAsSkipped) {
  ShowLog log;
  const auto banner = [](double key, double elapsed) {
    return ShowSeen{.kind = ShowKind::Banner,
                    .on = true,
                    .moving = true,
                    .visible = true,
                    .key = key,
                    .elapsed = elapsed};
  };
  const ShowSeen first = banner(0, 0);
  log.frame(0, kFrame, {&first, 1}, ShowKind::Banner);
  const ShowSeen sweeping = banner(0, 0.5);
  log.frame(0.5, kFrame, {&sweeping, 1}, ShowKind::Banner);
  log.skipped(true);
  const ShowSeen prompt = banner(0.6 - 0.55, 0.55);
  log.frame(0.6, kFrame, {&prompt, 1}, ShowKind::Banner);
  log.finish(1);
  ASSERT_EQ(log.entries().size(), 2u);
  EXPECT_EQ(log.entries()[1].cut(), ShowLog::Cut::SkipPressed);
  EXPECT_EQ(log.entries()[1].lateBy, 0);
}

// Another player's home pay queued behind the one B skips is still to come:
// it starts afresh after it, seen whole (HomePayShow timed the next home's
// die from the skipped one's end, long past on the jumped clock: never seen)
TEST(GameShowsTest, SkipLeavesTheNextHomesPayToCome) {
  Stage stage;
  stage.arrive(TestTables::snapshotWith(mainPart(1)));
  stage.frame();
  const TableGame::Played nextHome{2, {Kind::RollHomeDie, static_cast<int>(Resource::Food)}};
  stage.arrive(TestTables::snapshotWith(mainPart(1), {kHomePaysMinerals, nextHome}));
  stage.framesFor(0.5);
  ASSERT_TRUE(stage.shows.homePay().moving(stage.shows.showsNow()));
  stage.shows.skip(true);
  stage.frame();
  ASSERT_NE(stage.shows.homePay().current(), nullptr);
  EXPECT_EQ(stage.shows.homePay().current()->player, 2);
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
  const auto pays = stage.entries(ShowKind::HomePay);
  ASSERT_EQ(pays.size(), 2u);
  EXPECT_EQ(pays[1].cut(), ShowLog::Cut::None);
  EXPECT_GE(pays[1].seenSeconds, HomePayShow::kBots.seconds(1) - 2 * kFrame);
}

// A home's pay due the moment it came, B pressed before a frame of it was
// drawn (an impatient player, in the sweeps): it hadn't been seen, so it's
// still to come, and starts afresh after (it was jumped past, never seen)
TEST(GameShowsTest, SkipBeforeAShowsFirstFrameLeavesItToCome) {
  Stage stage;
  stage.arrive(TestTables::snapshotWith(mainPart(1)));
  stage.framesFor(0.2);
  stage.arrive(TestTables::snapshotWith(mainPart(1), {kHomePaysMinerals}));
  ASSERT_TRUE(stage.shows.homePay().moving(stage.shows.showsNow())); // (due now)
  stage.shows.skip(true);
  ASSERT_NE(stage.shows.homePay().current(), nullptr);
  EXPECT_GE(stage.shows.homePay().outAt(), stage.shows.showsNow());
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
  const auto pays = stage.entries(ShowKind::HomePay);
  ASSERT_EQ(pays.size(), 1u);
  EXPECT_EQ(pays[0].cut(), ShowLog::Cut::None);
  EXPECT_GE(pays[0].seenSeconds, HomePayShow::kBots.seconds(1) - 2 * kFrame);
}

// ...and what is animating goes straight to its end
TEST(GameShowsTest, SkipTakesAShowPlayingToItsEnd) {
  Stage stage;
  stage.arrive(TestTables::snapshotWith(mainPart(1)));
  stage.frame();
  stage.arrive(TestTables::snapshotWith(mainPart(1), {kEnforcerPlayed}));
  stage.framesFor(0.5);
  ASSERT_TRUE(stage.shows.skippable());
  stage.shows.skip(true);
  EXPECT_FALSE(stage.shows.cardPlay().moving(stage.shows.showsNow()));
  stage.frame();
  EXPECT_FALSE(stage.shows.holding());
  const auto plays = stage.entries(ShowKind::CardPlay);
  ASSERT_EQ(plays.size(), 1u);
  EXPECT_EQ(plays[0].cut(), ShowLog::Cut::SkipPressed);
}

namespace {
// The banners' titles and notes as they come, until the table's let go
std::vector<std::pair<std::string, std::string>> bannersUntilLetGo(Stage &stage) {
  std::vector<std::pair<std::string, std::string>> seen;
  stage.framesUntil([&] {
    if (const auto look = stage.shows.banner().at(stage.shows.gameNow()))
      if (seen.empty() || seen.back().first != look->title)
        seen.emplace_back(look->title, look->note);
    return !stage.shows.holding();
  });
  return seen;
}
} // namespace

// Someone reaching the target starts the final round (the round plays
// out): a banner says so, who and with how many, its music begins, and
// each turn after it is that player's last (the user's review: the end
// came unannounced)
TEST(GameShowsTest, TheFinalRoundIsAnnounced) {
  Stage stage;
  const PlayerNames names = namesOf();
  State before = mainPart(1);
  stage.arrive(TestTables::snapshotWith(before));
  stage.framesFor(0.1);
  EXPECT_EQ(stage.sounds.tunePlaying(), Tune::Game);
  State reached = before;
  reached.finalRound = true;
  stage.arrive(TestTables::snapshotWith(reached));
  EXPECT_EQ(stage.sounds.tunePlaying(), Tune::FinalRound);
  const auto first = bannersUntilLetGo(stage);
  ASSERT_EQ(first.size(), 1u);
  EXPECT_EQ(first[0].first, "FINAL ROUND");
  EXPECT_EQ(first[0].second,
            names[1] + " reached " + std::to_string(CosmicHex::points(reached, 1)) + " points");
  State next = reached;
  next.turn = 2;
  stage.arrive(TestTables::snapshotWith(next));
  const auto second = bannersUntilLetGo(stage);
  ASSERT_EQ(second.size(), 1u);
  EXPECT_EQ(second[0].first, names.upperOf(2) + "'S LAST TURN");
}

// ...but not when no one has a turn left in it (the last in the round
// reached it: the game ends as their turn does)
TEST(GameShowsTest, NoFinalRoundWithNoTurnsLeftInIt) {
  Stage stage;
  State before = mainPart(3);
  ASSERT_EQ((3 + 1) % before.players, before.first);
  stage.arrive(TestTables::snapshotWith(before));
  stage.framesFor(0.1);
  State reached = before;
  reached.finalRound = true;
  stage.arrive(TestTables::snapshotWith(reached));
  stage.frame();
  EXPECT_FALSE(stage.shows.banner().at(stage.shows.gameNow()).has_value());
  EXPECT_EQ(stage.sounds.tunePlaying(), Tune::Game);
}

// The HUD fades out as a show takes the stage and back in once it has
// given it back, over several frames each way (the user's review: it
// vanished and came back in one frame)
TEST(GameShowsTest, TheHudFadesOutForAShowAndBackIn) {
  Stage stage;
  stage.arrive(TestTables::snapshotWith(mainPart(1)));
  stage.framesFor(0.1);
  EXPECT_FLOAT_EQ(stage.shows.hudShown(), 1);
  stage.arrive(TestTables::snapshotWith(mainPart(1), {kEnforcerPlayed}));
  int partWayOut = 0, partWayIn = 0;
  bool gone = false;
  float last = 1;
  ASSERT_TRUE(stage.framesUntil([&] {
    const float shown = stage.shows.hudShown();
    if (shown > 0 && shown < 1)
      ++(gone ? partWayIn : partWayOut);
    gone = gone || shown == 0;
    EXPECT_LE(std::abs(shown - last), 0.25f); // (no jump between frames)
    last = shown;
    return gone && shown == 1;
  }));
  EXPECT_GE(partWayOut, 3);
  EXPECT_GE(partWayIn, 3);
}

// Bots Quick: a bot's turn at twice the pace on both clocks (its shows,
// its pieces and dice, its banners), yours as it is, Animations' pace on
// top; watching, every turn is a bot's
TEST(GameShowsTest, QuickBotsPaceABotsTurnNotYours) {
  Stage stage(true);
  stage.shows.setBots(Bots::Quick);
  const auto paceOver = [&](double seconds) {
    const double shows = stage.shows.showsNow(), game = stage.shows.gameNow();
    stage.framesFor(seconds);
    EXPECT_NEAR(stage.shows.gameNow() - game, stage.shows.showsNow() - shows, 1e-6);
    return (stage.shows.showsNow() - shows) / seconds;
  };
  stage.arrive(TestTables::snapshotWith(mainPart(1)));
  EXPECT_NEAR(paceOver(1), kQuickBotsRate, 0.05);
  stage.arrive(TestTables::snapshotWith(mainPart(0))); // (your turn)
  EXPECT_NEAR(paceOver(1), 1, 0.05);
  stage.shows.setAnimations(Animations::Quick);
  EXPECT_NEAR(paceOver(1), rateOf(Animations::Quick), 0.05);
  stage.arrive(TestTables::snapshotWith(mainPart(2)));
  EXPECT_NEAR(paceOver(1), rateOf(Animations::Quick) * kQuickBotsRate, 0.1);
  stage.shows.setBots(Bots::Normal); // (set back: at once)
  EXPECT_NEAR(paceOver(1), rateOf(Animations::Quick), 0.05);
  Stage watched;
  watched.shows.setBots(Bots::Quick);
  watched.arrive(TestTables::snapshotWith(mainPart(0)));
  const double from = watched.shows.showsNow();
  watched.framesFor(1);
  EXPECT_NEAR(watched.shows.showsNow() - from, kQuickBotsRate, 0.05);
}

// The start's placing says Confirm, as every placing does (the user's: it
// said "then End Turn", which isn't the button that places it)
TEST(GameShowsTest, TheStartsPlacingSaysConfirm) {
  Stage stage(true);
  State state = newGame(4, agreedRules(boardR3(), 4));
  state.phase = Phase::PlaceColony;
  state.turn = 0;
  stage.arrive(TestTables::snapshotWith(state));
  const auto look = stage.shows.banner().at(stage.shows.gameNow() + 1);
  ASSERT_TRUE(look.has_value());
  EXPECT_EQ(look->title, "YOUR HOME COLONY");
  EXPECT_NE(look->note.find("Confirm or A"), std::string::npos) << look->note;
  EXPECT_EQ(look->note.find("End Turn"), std::string::npos) << look->note;
}

// The first-time tips: each at its moment in a game you play, once (the
// app told, to keep it), on the touch panel; A or a touch closes it and
// the next waiting shows; none watching, none with tips off, and none
// again once seen
TEST(GameShowsTest, EachTipShowsOnceAtItsMoment) {
  Stage stage(true);
  BottomScreen screen(256, 192);
  stage.shows.setBottomScreen(&screen);
  std::vector<Tips> told;
  stage.shows.setHooks({.hold = {},
                        .play = {},
                        .diceRolled = {},
                        .closeUpTile = {},
                        .tipsSeen = [&](const Tips &tips) { told.push_back(tips); }});
  EXPECT_FALSE(stage.shows.closeTip()); // (none showing: the press is the game's)
  // (a find and a card in one state: the find's first, the card's waiting)
  stage.arrive(TestTables::snapshotWith(
      mainPart(2), {{2, {Kind::RevealFind, static_cast<int>(Find::Salvage)}}, kEnforcerPlayed}));
  ASSERT_EQ(stage.shows.tip(), Tip::Find);
  EXPECT_EQ(screen.tip(), Tip::Find);
  ASSERT_EQ(told.size(), 2u);
  EXPECT_TRUE(told.back().seen(Tip::Card));
  EXPECT_TRUE(stage.shows.closeTip());
  EXPECT_EQ(stage.shows.tip(), Tip::Card);
  EXPECT_TRUE(stage.shows.closeTip());
  EXPECT_FALSE(stage.shows.tip().has_value());
  EXPECT_FALSE(screen.tip().has_value());
  // (seen: not again)
  stage.arrive(TestTables::snapshotWith(mainPart(3), {kEnforcerPlayed}));
  EXPECT_FALSE(stage.shows.tip().has_value());
  // (the tip doesn't hold the table)
  EXPECT_FALSE(stage.shows.held(Hold::Stage) && stage.shows.tip().has_value());

  // Watching: none
  Stage watching(false);
  watching.arrive(TestTables::snapshotWith(mainPart(2), {kEnforcerPlayed}));
  EXPECT_FALSE(watching.shows.tip().has_value());
  // Tips off: none; the card's seen tips kept as they were
  Stage off(true);
  Tips tips;
  tips.setOn(false);
  off.shows.setTips(tips);
  off.arrive(TestTables::snapshotWith(mainPart(2), {kEnforcerPlayed}));
  EXPECT_FALSE(off.shows.tip().has_value());
  EXPECT_EQ(off.shows.tips(), tips);
}

// With tips on, your turn after the roll left idle a while (nothing over
// the board, no tip): a gentle hint at the foot of what to do next (the
// polish review's); a touch puts it away and its wait starts again; never
// on a bot's turn, nor with tips off
TEST(GameShowsTest, AnIdleTurnGetsAGentleHint) {
  const auto idleFor = [](Stage &stage, const TableSnapshot &snapshot) {
    stage.arrive(snapshot);
    stage.framesUntil([&] {
      return !stage.shows.showsPlaying() && !stage.shows.banner().moving(stage.shows.gameNow());
    });
  };
  TableSnapshot yours = TestTables::snapshotWith(mainPart(0));
  yours.yourMove = true;
  yours.moves = Game::legalActions(yours.state);
  const Tips allSeen = Tips::from("On roll build trade find card");
  Stage stage(true);
  BottomScreen screen(256, 192);
  stage.shows.setBottomScreen(&screen);
  stage.shows.setTips(allSeen);
  idleFor(stage, yours);
  stage.framesFor(GameShows::kIdleHintSeconds - 1);
  EXPECT_FALSE(screen.idleHintShown());
  stage.framesFor(2);
  ASSERT_TRUE(screen.idleHintShown());
  EXPECT_NE(screen.idleHintWords().find("End turn"), std::string_view::npos);
  stage.shows.answerTouch(); // (a touch: away, and the wait again)
  stage.frame();
  EXPECT_FALSE(screen.idleHintShown());
  stage.framesFor(GameShows::kIdleHintSeconds + 1);
  EXPECT_TRUE(screen.idleHintShown());

  // A bot's turn: none
  Stage bots(true);
  BottomScreen botsScreen(256, 192);
  bots.shows.setBottomScreen(&botsScreen);
  bots.shows.setTips(allSeen);
  idleFor(bots, TestTables::snapshotWith(mainPart(1)));
  bots.framesFor(GameShows::kIdleHintSeconds + 1);
  EXPECT_FALSE(botsScreen.idleHintShown());
  // Tips off: none
  Stage off(true);
  BottomScreen offScreen(256, 192);
  off.shows.setBottomScreen(&offScreen);
  Tips none;
  none.setOn(false);
  off.shows.setTips(none);
  idleFor(off, yours);
  off.framesFor(GameShows::kIdleHintSeconds + 1);
  EXPECT_FALSE(offScreen.idleHintShown());
}

namespace {
// A game played on until `phase`, as yours to move on (the moves the
// rules allow sent with it), `played` just made
TableSnapshot yourChoiceAt(Phase phase, std::vector<TableGame::Played> played = {}) {
  const State state =
      TestTables::playedBuyingUntil([&](const State &s) { return s.phase == phase; });
  TableSnapshot snapshot = TestTables::snapshotWith(state, std::move(played));
  snapshot.yourMove = true;
  snapshot.moves = Game::legalActions(state);
  return snapshot;
}
} // namespace

// The star's choice (the user's: it came up on the touch panel while the
// home's die still spun): the picker waits while the turn's banner sweeps
// and the die comes out and spins, and opens as it lands on the star
TEST(GameShowsTest, TheStarsChoiceOpensOnceTheDieHasLanded) {
  Stage stage(true);
  BottomScreen screen(256, 192);
  stage.shows.setBottomScreen(&screen);
  TableSnapshot choosing = yourChoiceAt(Phase::HomeIncome);
  const int turn = choosing.state.turn;
  choosing.played = {{turn, {Kind::RollHomeDie, kResources}}};
  stage.arrive(TestTables::snapshotWith(mainPart((turn + 3) % 4)));
  stage.frame();
  stage.arrive(choosing); // (a new turn: its banner, then the die)
  ASSERT_TRUE(stage.shows.banner().moving(stage.shows.gameNow()));
  bool dieSeen = false;
  ASSERT_TRUE(stage.framesUntil([&] {
    const double t = stage.shows.showsNow();
    const bool landed = stage.shows.homePay().waitingForChoice(t);
    dieSeen = dieSeen || stage.shows.homePay().moving(t);
    if (!landed) {
      EXPECT_NE(screen.mode(), BottomScreen::Mode::Resources) << "at " << stage.now;
      EXPECT_TRUE(stage.shows.yourChoiceWaits()) << "at " << stage.now;
    }
    return landed;
  }));
  EXPECT_TRUE(dieSeen);
  stage.frame(); // (opened in the frame it landed in, or the next)
  EXPECT_EQ(screen.mode(), BottomScreen::Mode::Resources);
  // (answered once its banner has been read, as a person answers it)
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.yourChoiceWaits(); }));
  EXPECT_FALSE(stage.shows.banner().moving(stage.shows.gameNow()));
}

// The star's choice waits for you with a card played queued behind its home's
// die (all a device back after a while missed can come in one state: two cards,
// then your home's roll): the card isn't playing either, however long the choice
// takes, so a player waiting for the shows to finish makes it
TEST(GameShowsTest, ACardPlayedBehindTheStarDoesntHoldUpItsChoice) {
  Stage stage(true);
  BottomScreen screen(256, 192);
  stage.shows.setBottomScreen(&screen);
  TableSnapshot choosing = yourChoiceAt(Phase::HomeIncome);
  const int turn = choosing.state.turn, before = (turn + 3) % 4;
  choosing.played = {{before, {Kind::PlayEnforcer}},
                     {before, {Kind::PlayEnforcer}},
                     {turn, {Kind::RollHomeDie, kResources}}};
  stage.arrive(TestTables::snapshotWith(choosing.state));
  stage.frame();
  stage.arrive(choosing);
  ASSERT_TRUE(stage.framesUntil(
      [&] { return stage.shows.homePay().waitingForChoice(stage.shows.showsNow()); }));
  ASSERT_NE(stage.shows.cardPlay().current(), nullptr); // (still to come)
  for (int i = 0; i < 60; ++i) {
    stage.betweenFrames();
    ASSERT_FALSE(stage.shows.showsPlaying()) << "at " << stage.now;
    stage.frame();
  }
  EXPECT_EQ(screen.mode(), BottomScreen::Mode::Resources);
}

namespace {
// `turns` turns a device missed, from seat 1's on, as the host sent them: each
// its roll, which pays you, a card played, then its end and the next home's
// pay. The last left at its roll
std::vector<TableSnapshot> turnsMissed(int turns, State state = mainPart(1)) {
  std::vector<TableSnapshot> missed;
  for (int turn = 0; turn < turns; ++turn) {
    const int player = state.turn;
    state.player[0].resources[0] += 2;
    missed.push_back(fromTheHost(state, {{player, {Kind::Roll, 1 + turn % 6, 1 + turn % 5}}}));
    if (turn + 1 == turns)
      break;
    missed.push_back(fromTheHost(state, {{player, {Kind::PlayEnforcer}}}));
    state.turn = player % 3 + 1;
    missed.push_back(
        fromTheHost(state, {{player, {Kind::EndTurn}}, {state.turn, kHomePaysMinerals.action}}));
  }
  return missed;
}
// ...all in one state but the last roll, as a seat's table tells what it missed
// while its link was lost (SeatTable::takeSnapshot)
std::vector<TableSnapshot> toldAtOnce(const std::vector<TableSnapshot> &missed) {
  TableSnapshot before = missed[missed.size() - 2];
  before.played.clear();
  for (const TableSnapshot &one : missed)
    if (&one != &missed.back())
      before.played.insert(before.played.end(), one.played.begin(), one.played.end());
  return {before, missed.back()};
}
// The rolls whose numbers show till nothing's left to
std::vector<std::pair<int, int>> numbersShown(Stage &stage, double seconds) {
  std::vector<std::pair<int, int>> numbers;
  bool showing = false;
  EXPECT_TRUE(stage.framesUntil(
      [&] {
        const bool now = stage.shows.roll().stage() == RollDice::Stage::Showing;
        if (now && !showing)
          numbers.push_back(stage.shows.roll().rolled());
        showing = now;
        return !stage.shows.holding();
      },
      seconds));
  return numbers;
}
} // namespace

// A device back after a while, many rolls behind: it's up to date in seconds
// however many it missed, only the last roll shown, with what it paid. One or
// two behind, as a slow device gets while it's played on, shows them all
TEST(GameShowsTest, BetweenDevicesOnlyTheLastRollIsShownFarBehind) {
  for (const bool atOnce : {false, true}) {
    for (const int turns : {1, 2, 3, 4, 60}) {
      if (atOnce && turns < 3)
        continue; // (what a lost link missed: one missed and the last, shown as they are)
      SCOPED_TRACE(std::to_string(turns) + (atOnce ? " turns told at once" : " turns"));
      Stage stage(true);
      BottomScreen screen(256, 192);
      stage.shows.setBottomScreen(&screen);
      stage.arrive(fromTheHost(mainPart(1)));
      stage.framesFor(3);
      const std::vector<TableSnapshot> missed = turnsMissed(turns);
      const TableSnapshot &last = missed.back();
      for (const TableSnapshot &one : atOnce ? toldAtOnce(missed) : missed)
        stage.arrive(one);
      const double back = stage.now;
      const auto numbers = numbersShown(stage, 60);
      const Action &roll = last.played.front().action;
      const bool far = turns >= GameShows::kRollsFarBehind;
      EXPECT_EQ(numbers.size(), far ? 1u : missed.size() / 3 + 1);
      ASSERT_FALSE(numbers.empty());
      EXPECT_EQ(numbers.back(), (std::pair{roll.a, roll.b}));
      if (far) {
        EXPECT_LT(stage.now - back, 10);
      }
      EXPECT_EQ(stage.shows.latest()->state, last.state);
      EXPECT_EQ(stage.entries(ShowKind::CardPlay).size(), far ? 0u : numbers.size() - 1);
    }
  }
}

// ...and what came after that roll while it was away is left out too: once its
// pay has shown, the game is as it was as they came back, whose turn it is said
TEST(GameShowsTest, BetweenDevicesFarBehindTheTurnNowIsNext) {
  for (const bool atOnce : {false, true}) {
    SCOPED_TRACE(atOnce ? "told at once" : "each by itself");
    Stage stage(true);
    stage.arrive(fromTheHost(mainPart(1)));
    stage.framesFor(3);
    std::vector<TableSnapshot> missed = turnsMissed(7);
    const TableSnapshot roll = missed.back();
    const std::vector<TableGame::Played> after{
        {1, {Kind::PlayEnforcer}}, {1, {Kind::PlayEnforcer}}, {1, {Kind::EndTurn}}};
    State now = roll.state;
    now.turn = 2;
    now.player[2].badges += 1;
    if (atOnce) {
      missed = toldAtOnce(missed);
      missed.push_back(fromTheHost(now, after));
    } else {
      for (const TableGame::Played &move : after)
        missed.push_back(fromTheHost(move.action.kind == Kind::EndTurn ? now : roll.state, {move}));
    }
    for (const TableSnapshot &one : missed)
      stage.arrive(one);
    const double back = stage.now;
    // (the cards it paid you dropping in first, to the end)
    ASSERT_TRUE(stage.framesUntil([&] { return stage.shows.latest()->state == roll.state; }));
    int handFrames = 0;
    ASSERT_TRUE(stage.framesUntil([&] {
      handFrames += stage.shows.hand().showing(stage.shows.showsNow()) ? 1 : 0;
      return stage.shows.latest()->state == now;
    }));
    EXPECT_GT(handFrames * kFrame,
              2 * HandShow::kSecondsPiles + HandShow::kSecondsCard + HandShow::kSecondsHold);
    EXPECT_LT(stage.now - back, 11);
    EXPECT_FALSE(stage.shows.rollPay().waiting());
    EXPECT_TRUE(stage.shows.banner().moving(stage.shows.gameNow()));
    EXPECT_EQ(stage.shows.scorePops().badge(2, now.player[2].badges - 1, stage.shows.showsNow()),
              1);
    ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
    EXPECT_TRUE(stage.entries(ShowKind::CardPlay).empty());
    // (and what comes from then on is shown)
    stage.arrive(fromTheHost(now, {{2, {Kind::PlayEnforcer}}}));
    stage.frame();
    EXPECT_NE(stage.shows.cardPlay().current(), nullptr);
  }
}

// ...but the same turn still going on isn't said again, nor one after a win
TEST(GameShowsTest, BetweenDevicesFarBehindOnlyANewTurnIsSaid) {
  for (const bool won : {false, true}) {
    SCOPED_TRACE(won ? "won" : "the same turn");
    Stage stage(true);
    stage.arrive(fromTheHost(mainPart(1)));
    stage.framesFor(3);
    std::vector<TableSnapshot> missed = turnsMissed(7);
    State now = missed.back().state;
    if (won) {
      now.winner = now.turn;
      now.turn = 2;
    } else {
      now.player[2].badges += 1;
    }
    missed.push_back(fromTheHost(now, {{1, {won ? Kind::EndTurn : Kind::PlayEnforcer}}}));
    for (const TableSnapshot &one : missed)
      stage.arrive(one);
    ASSERT_TRUE(stage.framesUntil([&] { return stage.shows.latest()->state == now; }));
    stage.frame();
    EXPECT_FALSE(stage.shows.banner().moving(stage.shows.gameNow()));
    EXPECT_FALSE(stage.shows.holding());
  }
}

// ...what it missed is as it is at once: the game as it was just before that
// last roll, whose turn it is said, and nothing of the turns before moving,
// queued or heard. Its number still tells nothing early
TEST(GameShowsTest, BetweenDevicesFarBehindTheGameIsAsItIsAtOnce) {
  Stage stage(true);
  BottomScreen screen(256, 192);
  stage.shows.setBottomScreen(&screen);
  stage.arrive(fromTheHost(mainPart(1)));
  stage.framesFor(3);
  const std::vector<TableSnapshot> missed = turnsMissed(8);
  const State &before = missed[missed.size() - 2].state;
  // (the first of them under way as the rest come: its dice out)
  stage.arrive(missed.front());
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.roll().idle(); }));
  for (const TableSnapshot &one : missed)
    if (&one != &missed.front())
      stage.arrive(one);
  const std::size_t heard = stage.soundLog.entries().size();
  stage.frame();
  EXPECT_TRUE(stage.shows.roll().idle());
  EXPECT_EQ(stage.shows.latest()->state, before);
  EXPECT_EQ(stage.shows.homePay().current(), nullptr);
  EXPECT_EQ(stage.shows.cardPlay().current(), nullptr);
  EXPECT_FALSE(stage.shows.hand().queued());
  EXPECT_FALSE(stage.shows.rollPay().waiting());
  EXPECT_FALSE(stage.shows.piecesMoving());
  EXPECT_TRUE(stage.shows.holding()); // (the last roll still to show)
  // (that banner's sound alone)
  ASSERT_EQ(stage.soundLog.entries().size(), heard + 1);
  EXPECT_EQ(stage.soundLog.entries().back().moment, SoundMoment::Banner);
  ASSERT_TRUE(stage.shows.banner().moving(stage.shows.gameNow()));
  ASSERT_TRUE(stage.framesUntil([&] {
    if (stage.shows.roll().stage() != RollDice::Stage::Going) {
      EXPECT_EQ(stage.shows.latest()->state, before) << "at " << stage.now;
    }
    return stage.shows.roll().stage() == RollDice::Stage::Going;
  }));
  EXPECT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
  EXPECT_EQ(stage.shows.latest()->state, missed.back().state);
  // (the table told to hold and to go on by turns, neither twice)
  EXPECT_EQ(std::ranges::adjacent_find(stage.holds), stage.holds.end());
}

// What was on the screens as their device went to sleep goes gently, not in a
// frame: the camera eases back from close to a ship, at once, and the HUD fades
// back in
TEST(GameShowsTest, BetweenDevicesWhatWasOnTheScreensGoesGently) {
  Stage stage(true);
  stage.shows.setCloseUps(CloseUps::Everyone);
  moveShip(stage, 1, Corner{{0, 0}, 0}, Corner{{1, 0}, 1});
  ASSERT_TRUE(stage.framesUntil([&] { return nearnessDrawn(stage) > 1.9f; }));
  for (const TableSnapshot &one : turnsMissed(8))
    stage.arrive(one);
  const float before = nearnessDrawn(stage);
  stage.frame();
  EXPECT_FALSE(stage.shows.piecesMoving());
  EXPECT_NEAR(nearnessDrawn(stage), before, 0.05f);
  const double back = stage.now;
  ASSERT_TRUE(stage.framesUntil([&] {
    nearnessDrawn(stage);
    return !stage.shows.camera().away();
  }));
  EXPECT_LT(stage.now - back, 2.25 + GameShows::kSecondsHeldClose / 2); // (not held close first)

  Stage card(true);
  card.arrive(fromTheHost(mainPart(1)));
  card.framesFor(3);
  card.arrive(fromTheHost(mainPart(1), {kEnforcerPlayed}));
  ASSERT_TRUE(card.framesUntil([&] { return card.shows.hudShown() == 0; }));
  for (const TableSnapshot &one : turnsMissed(8))
    card.arrive(one);
  card.frame();
  EXPECT_EQ(card.shows.cardPlay().current(), nullptr);
  EXPECT_LT(card.shows.hudShown(), 0.25f);
  EXPECT_TRUE(card.framesUntil([&] { return card.shows.hudShown() == 1; }, 2));
}

// The last roll missed was yours, a bot's for you: it isn't asked for as you come
// back, on the banner or the touch panel
TEST(GameShowsTest, BetweenDevicesARollMissedIsntAskedFor) {
  Stage stage(true);
  BottomScreen screen(256, 192);
  stage.shows.setBottomScreen(&screen);
  stage.arrive(fromTheHost(mainPart(1)));
  stage.framesFor(3);
  std::vector<TableSnapshot> missed = turnsMissed(6);
  missed.push_back(yourRollFromTheHost({kTurnBeforeEnded}));
  missed.push_back(hostsRoll(0, 2, 6));
  for (const TableSnapshot &one : missed)
    stage.arrive(one);
  ASSERT_TRUE(stage.framesUntil([&] {
    EXPECT_EQ(screen.buttonAt(BoardButtons::Button::Roll), std::nullopt) << "at " << stage.now;
    EXPECT_FALSE(stage.shows.yourRollWaits()) << "at " << stage.now;
    return stage.shows.roll().stage() == RollDice::Stage::Showing;
  }));
  EXPECT_EQ(stage.shows.roll().rolled(), (std::pair{2, 6}));
}

// A device behind a view, or its pause menu, or paused: the game stays as they
// left it till they come back to it, and is caught up with then
TEST(GameShowsTest, BetweenDevicesNothingIsCaughtUpWithBehindAMenu) {
  for (const std::string behind : {"menu", "view", "pause"}) {
    SCOPED_TRACE(behind);
    Stage stage(true);
    BottomScreen screen(256, 192);
    stage.shows.setBottomScreen(&screen);
    stage.arrive(fromTheHost(mainPart(1)));
    stage.framesFor(3);
    const auto leaveOrComeBack = [&](bool leave) {
      if (behind == "menu") {
        stage.shows.setInGame(!leave);
        stage.shows.holdFor(GameShows::Hold::Menu, leave);
      } else if (behind == "view") {
        screen.tap(10, 10, std::nullopt); // (Show resources, and again to close it)
      } else {
        stage.shows.togglePaused();
      }
      stage.frame();
    };
    leaveOrComeBack(true);
    ASSERT_TRUE(stage.shows.holding());
    const std::vector<TableSnapshot> missed = turnsMissed(8);
    for (const TableSnapshot &one : missed)
      stage.arrive(one);
    stage.framesFor(5);
    EXPECT_EQ(stage.shows.latest()->state, mainPart(1));
    leaveOrComeBack(false);
    EXPECT_EQ(numbersShown(stage, 10).size(), 1u);
    EXPECT_EQ(stage.shows.latest()->state, missed.back().state);
  }
}

// An app opened again whose board's still coming down as the game goes on
// without it, a device that then slept: the board it began with stays till it's
// down, and is caught up with then
TEST(GameShowsTest, BetweenDevicesNothingIsCaughtUpWithAsTheBoardComesDown) {
  Stage stage(true);
  stage.shows.startGame(true, namesOf(true), true);
  TableSnapshot asItIs = fromTheHost(mainPart(1));
  asItIs.underWay = true;
  stage.arrive(asItIs);
  stage.frame();
  const std::vector<TableSnapshot> missed = turnsMissed(8);
  for (TableSnapshot one : missed) {
    one.underWay = true;
    stage.arrive(one);
  }
  stage.framesFor(2);
  EXPECT_EQ(stage.shows.latest()->state, asItIs.state);
  EXPECT_FALSE(stage.shows.banner().moving(stage.shows.gameNow()));
  stage.shows.boardDown();
  EXPECT_EQ(numbersShown(stage, 12).size(), 1u);
  EXPECT_EQ(stage.shows.latest()->state, missed.back().state);
}

// The final round begun among the turns missed: its music plays, and the turn
// now is that player's last, though its banner's been and gone
TEST(GameShowsTest, BetweenDevicesTheFinalRoundIsntMissed) {
  Stage stage(true);
  stage.arrive(fromTheHost(mainPart(1)));
  stage.framesFor(3);
  std::vector<TableSnapshot> missed = turnsMissed(5);
  for (std::size_t i = 4; i < missed.size(); ++i)
    missed[i].state.finalRound = true;
  for (const TableSnapshot &one : missed)
    stage.arrive(one);
  stage.frame();
  EXPECT_EQ(stage.sounds.tunePlaying(), Tune::FinalRound);
  const auto banners = bannersUntilLetGo(stage);
  ASSERT_EQ(banners.size(), 1u);
  EXPECT_EQ(banners[0].first, namesOf(true).upperOf(missed.back().state.turn) + "'S LAST TURN");
}

// Your choice at the end of all you missed opens, once its show has shown it
TEST(GameShowsTest, BetweenDevicesYourChoiceComesAfterAllYouMissed) {
  Stage stage(true);
  BottomScreen screen(256, 192);
  stage.shows.setBottomScreen(&screen);
  TableSnapshot choosing = yourChoiceAt(Phase::HomeIncome);
  State before = choosing.state;
  before.phase = Phase::Main;
  before.turn = 1;
  stage.arrive(fromTheHost(before));
  stage.framesFor(3);
  std::vector<TableSnapshot> missed = turnsMissed(9, before);
  choosing.hostRolls = true;
  choosing.played = {{missed.back().state.turn, {Kind::EndTurn}},
                     {choosing.state.turn, {Kind::RollHomeDie, kResources}}};
  missed.push_back(choosing);
  for (const TableSnapshot &one : missed)
    stage.arrive(one);
  EXPECT_TRUE(
      stage.framesUntil([&] { return screen.mode() == BottomScreen::Mode::Resources; }, 15));
  EXPECT_EQ(stage.shows.latest()->state, choosing.state);
}

// CHOOSE A RESOURCE seen for one frame (0.02 s, in many scripted games):
// the scripted player answered the star's choice in the frame its banner
// came in, which then went at once; and a state the table sent before it
// took the answer opened the choice again for a frame, its banner with it.
// The choice is answered once its banner has gone, and one answered isn't
// asked again until the game has moved on
TEST(GameShowsTest, TheStarsChoiceBannerIsReadAndNotAskedAgainOnceAnswered) {
  Stage stage(true);
  BottomScreen screen(256, 192);
  stage.shows.setBottomScreen(&screen);
  TableSnapshot choosing = yourChoiceAt(Phase::HomeIncome);
  const int turn = choosing.state.turn;
  choosing.played = {{turn, {Kind::RollHomeDie, kResources}}};
  stage.arrive(TestTables::snapshotWith(mainPart((turn + 3) % 4)));
  stage.frame();
  stage.arrive(choosing);
  ASSERT_TRUE(stage.framesUntil([&] { return screen.mode() == BottomScreen::Mode::Resources; }));
  stage.frame();
  // The choice's banner sweeps, and the scripted player waits for it
  ASSERT_TRUE(stage.shows.banner().moving(stage.shows.gameNow()));
  EXPECT_TRUE(stage.shows.yourChoiceWaits());
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.yourChoiceWaits(); }));
  const std::size_t banners = stage.entries(ShowKind::Banner).size();
  // Answered; then the state from before the answer again, still asking
  ASSERT_TRUE(screen.resourceChoice().has_value());
  stage.shows.play(screen.resourceChoice()->actions.front());
  stage.frame();
  TableSnapshot before = choosing;
  before.played.clear();
  stage.arrive(before);
  for (int i = 0; i < 10; ++i) {
    stage.frame();
    EXPECT_FALSE(stage.shows.banner().showing(stage.shows.gameNow())) << "frame " << i;
  }
  EXPECT_EQ(stage.entries(ShowKind::Banner).size(), banners);
  // Every banner seen was seen for longer than a frame or two
  for (const ShowLog::Entry &entry : stage.entries(ShowKind::Banner))
    EXPECT_GT(entry.seenSeconds, 0.1) << "at " << entry.startedAt;
}

// The cards to keep after buying wait for the cards dealt to be thrown
// onto the stage and turned over, then open
TEST(GameShowsTest, TheCardsToKeepOpenOnceDealt) {
  Stage stage(true);
  BottomScreen screen(256, 192);
  stage.shows.setBottomScreen(&screen);
  stage.arrive(yourChoiceAt(Phase::KeepContract));
  ASSERT_TRUE(stage.shows.dealt().on());
  ASSERT_TRUE(stage.framesUntil([&] {
    const bool dealing = stage.shows.dealt().dealing(stage.shows.showsNow());
    if (dealing) {
      EXPECT_NE(screen.mode(), BottomScreen::Mode::Keep) << "at " << stage.now;
    }
    return !dealing;
  }));
  stage.frame();
  EXPECT_EQ(screen.mode(), BottomScreen::Mode::Keep);
}

// A choice still to make stays open while the game waits for someone away
// (WaitingWords), on both screens as it was, the words over it: the cards to
// keep, and a home's star's. Made then, it's sent, for the host to make once
// they're back
TEST(GameShowsTest, AChoiceStaysOpenWhileTheGameWaits) {
  for (const Phase phase : {Phase::KeepContract, Phase::HomeIncome}) {
    const bool keeps = phase == Phase::KeepContract;
    Stage stage(true);
    BottomScreen screen(256, 192);
    stage.shows.setBottomScreen(&screen);
    stage.shows.startGame(true, namesAcrossDevices(), false);
    TableSnapshot choosing = yourChoiceAt(phase);
    if (!keeps)
      choosing.played = {{choosing.state.turn, {Kind::RollHomeDie, kResources}}};
    stage.arrive(choosing);
    const auto mode = keeps ? BottomScreen::Mode::Keep : BottomScreen::Mode::Resources;
    ASSERT_TRUE(stage.framesUntil([&] { return screen.mode() == mode; }));
    ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.yourChoiceWaits(); }));
    screen.press(BottomScreen::Key::Right);
    const auto chosen = std::pair{screen.keepChosen(), screen.resourceInFocus()};
    const auto over = stage.shows.overBoard();
    stage.arrive(waitingFor(choosing, bitOf(kAda)));
    ASSERT_TRUE(stage.framesUntil([&] { return stage.shows.saysWhomItWaitsFor(); }, 3)) << keeps;
    stage.framesFor(20);
    EXPECT_TRUE(stage.shows.saysWhomItWaitsFor());
    EXPECT_EQ(stage.shows.overBoard(), over) << keeps;
    EXPECT_EQ(screen.mode(), mode) << keeps;
    EXPECT_EQ((std::pair{screen.keepChosen(), screen.resourceInFocus()}), chosen);
    EXPECT_TRUE(stage.shows.use(screen.press(BottomScreen::Key::Confirm))) << keeps;
    stage.frame();
    EXPECT_EQ(stage.played.size(), 1u) << keeps;
  }
}

// The cards dealt after buying wait for the stage: thrown from when it's
// theirs, not from when they came (thrown unseen under a home's pay, they
// appeared at once, turned over, as it ended)
TEST(GameShowsTest, TheCardsDealtWaitForTheStage) {
  Stage stage(true);
  BottomScreen screen(256, 192);
  stage.shows.setBottomScreen(&screen);
  TableSnapshot keeping = yourChoiceAt(Phase::KeepContract);
  keeping.played = {
      {keeping.state.turn, {Kind::RollHomeDie, static_cast<int>(Resource::Minerals)}}};
  stage.arrive(keeping);
  ASSERT_TRUE(stage.shows.dealt().on());
  bool homePaySeen = false;
  ASSERT_TRUE(stage.framesUntil([&] {
    homePaySeen = homePaySeen || stage.shows.overBoard() == GameShows::OverBoard::HomePay;
    return stage.shows.overBoard() == GameShows::OverBoard::Dealt;
  }));
  EXPECT_TRUE(homePaySeen);
  EXPECT_LT(stage.shows.dealt().thrown(0, stage.shows.showsNow()), 0.2f);
  EXPECT_TRUE(stage.shows.dealt().dealing(stage.shows.showsNow()));
}

namespace {
// The dice thrown on a bot's turn, on `stage`
void throwTheDice(Stage &stage) {
  stage.arrive(TestTables::snapshotWith(mainPart(1)));
  stage.frame();
  TableSnapshot rolling = TestTables::snapshotWith(mainPart(1));
  rolling.waitingForDice = true;
  rolling.diceSeed = 7;
  stage.arrive(rolling);
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.roll().idle(); }));
}
} // namespace

// The cards dealt after buying wait for the dice out (bought as a roll
// landed, the table knowing it before its dice settled, they were thrown
// over the rolling dice, the roll's number coming up between them): thrown
// once the dice have gone, and the cards to keep open after
TEST(GameShowsTest, TheCardsDealtWaitForTheDice) {
  Stage stage(true);
  BottomScreen screen(256, 192);
  stage.shows.setBottomScreen(&screen);
  throwTheDice(stage);
  stage.arrive(yourChoiceAt(Phase::KeepContract));
  ASSERT_TRUE(stage.shows.dealt().on());
  bool diceSeen = false;
  ASSERT_TRUE(stage.framesUntil([&] {
    const bool out = !stage.shows.roll().idle();
    diceSeen = diceSeen || out;
    if (out) {
      EXPECT_NE(stage.shows.overBoard(), GameShows::OverBoard::Dealt) << "at " << stage.now;
      EXPECT_NE(screen.mode(), BottomScreen::Mode::Keep) << "at " << stage.now;
    }
    return stage.shows.overBoard() == GameShows::OverBoard::Dealt;
  }));
  EXPECT_TRUE(diceSeen);
  EXPECT_LT(stage.shows.dealt().thrown(0, stage.shows.showsNow()), 0.2f);
  ASSERT_TRUE(stage.framesUntil([&] { return screen.mode() == BottomScreen::Mode::Keep; }));
}

// Points and badges sound as they pop in on the HUD (ScorePops' clock):
// your points each a step higher, full; another player's softer; your badge
// a pair, higher than your points' notes. Nothing at the first look, and
// every sound in line with the shows
TEST(GameShowsTest, PointsAndBadgesSoundAsTheyPop) {
  Stage stage(true);
  State state = mainPart(1);
  stage.arrive(TestTables::snapshotWith(state, {}));
  stage.framesFor(1);
  EXPECT_TRUE(stage.heard(SoundMoment::Point).empty());
  state.stations.push_back({.at = HexGrid::corner(Hex{0, 0}, 0), .owner = 0});
  state.stations.push_back({.at = HexGrid::corner(Hex{0, 0}, 2), .owner = 0});
  state.stations.push_back({.at = HexGrid::corner(Hex{0, 0}, 4), .owner = 1});
  ++state.player[0].badges;
  const double won = stage.now;
  stage.arrive(TestTables::snapshotWith(state, {}));
  stage.framesFor(2);
  const auto points = stage.heard(SoundMoment::Point);
  ASSERT_EQ(points.size(), 3u);
  std::vector<SoundLog::Entry> yours, theirs;
  for (const SoundLog::Entry &entry : points)
    (entry.volume >= points[0].volume && entry.volume >= points.back().volume ? yours : theirs)
        .push_back(entry);
  ASSERT_EQ(yours.size(), 2u);
  ASSERT_EQ(theirs.size(), 1u);
  EXPECT_NEAR(theirs[0].volume, yours[0].volume * kQuieterBots, 1e-4);
  EXPECT_GT(yours[1].pitch, yours[0].pitch);
  EXPECT_GT(yours[1].at, yours[0].at);
  for (const SoundLog::Entry &entry : points) { // (as they pop: within the pops' time)
    EXPECT_GE(entry.at, won);
    EXPECT_LE(entry.at, won + ScorePops::kSeconds + ScorePops::kStagger + 2 * kFrame);
  }
  const auto badge = stage.heard(SoundMoment::Badge);
  ASSERT_EQ(badge.size(), kBadgeSteps.size());
  EXPECT_GT(badge[1].pitch, badge[0].pitch);
  EXPECT_GT(badge[0].pitch, yours[1].pitch);
  EXPECT_TRUE(soundsOutOfLine(stage.log, stage.soundLog, kFrame).empty());
}

// The dice sound with their show: thrown as they're thrown, knocking as the
// physics hears them hit, the roll as its number comes, before it's sent
TEST(GameShowsTest, TheDiceSoundWithTheirShow) {
  Stage stage;
  throwTheDice(stage);
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.rolled.empty(); }));
  const auto dice = stage.entries(ShowKind::Dice);
  ASSERT_EQ(dice.size(), 1u);
  const auto thrown = stage.heard(SoundMoment::DiceThrow);
  ASSERT_EQ(thrown.size(), 1u);
  EXPECT_DOUBLE_EQ(thrown[0].at, dice[0].startedAt);
  const auto knocks = stage.heard(SoundMoment::DiceKnock);
  EXPECT_GE(knocks.size(), 3u); // (two dice bouncing off the glass and each other)
  const auto result = stage.heard(SoundMoment::RollResult);
  ASSERT_EQ(result.size(), 1u);
  for (const SoundLog::Entry &knock : knocks) {
    EXPECT_GT(knock.at, thrown[0].at);
    EXPECT_LT(knock.at, result[0].at);
  }
  EXPECT_TRUE(soundsOutOfLine(stage.log, stage.soundLog, kFrame).empty());
}

// The dice's warp sounds once, as they crouch under the badge about to go up
// (RollExit::kSoundAt into their leaving), within their show, and the roll's
// result after it, as they're in the badge and its number shows
// (RollExit::kSecondsToBadge); at Animations Quick, at the quicker times
TEST(GameShowsTest, TheDiceSoundAsTheyWarp) {
  for (const Animations pace : {Animations::Full, Animations::Quick}) {
    Stage stage;
    stage.shows.setAnimations(pace);
    throwTheDice(stage);
    ASSERT_TRUE(
        stage.framesUntil([&] { return stage.shows.roll().stage() == RollDice::Stage::Leaving; }));
    const double leftAt = stage.now;
    EXPECT_TRUE(stage.heard(SoundMoment::DiceWarp).empty());
    EXPECT_TRUE(stage.heard(SoundMoment::RollResult).empty());
    ASSERT_TRUE(
        stage.framesUntil([&] { return stage.shows.roll().stage() == RollDice::Stage::Showing; }));
    const auto results = stage.heard(SoundMoment::RollResult);
    ASSERT_EQ(results.size(), 1u);
    EXPECT_NEAR(results[0].at, stage.now, 1e-6); // (with the number)
    EXPECT_NEAR(results[0].at - leftAt, RollExit::kSecondsToBadge / rateOf(pace), 1.5 * kFrame);
    ASSERT_TRUE(stage.framesUntil([&] { return stage.shows.roll().idle(); }));
    const auto warps = stage.heard(SoundMoment::DiceWarp);
    ASSERT_EQ(warps.size(), 1u);
    EXPECT_EQ(warps[0].show, ShowKind::Dice);
    EXPECT_NEAR(warps[0].at - leftAt, RollExit::kSoundAt / rateOf(pace), 1.5 * kFrame);
    EXPECT_LT(warps[0].volume, stage.heard(SoundMoment::RollResult)[0].volume);
    stage.framesFor(1);
    EXPECT_EQ(stage.heard(SoundMoment::DiceWarp).size(), 1u);
    EXPECT_EQ(stage.soundLog.heldBack(SoundMoment::DiceWarp), 0u); // (nor asked for again)
    EXPECT_TRUE(soundsOutOfLine(stage.log, stage.soundLog, kFrame).empty());
  }
}

// ...and not if B takes the dice away before then: straight to the number, and
// its sound
TEST(GameShowsTest, BTakesTheDiceAwayWithoutTheirWarp) {
  Stage stage;
  throwTheDice(stage);
  ASSERT_TRUE(
      stage.framesUntil([&] { return stage.shows.roll().stage() == RollDice::Stage::Leaving; }));
  ASSERT_TRUE(stage.shows.skippable());
  stage.shows.skip(true);
  EXPECT_EQ(stage.shows.roll().stage(), RollDice::Stage::Showing);
  EXPECT_EQ(stage.heard(SoundMoment::RollResult).size(), 1u);
  stage.framesFor(RollDice::kSecondsShowing + 0.5);
  EXPECT_TRUE(stage.shows.roll().idle());
  EXPECT_TRUE(stage.heard(SoundMoment::DiceWarp).empty());
}

namespace {
// `stage`'s dice on to the start of `there`
void untilRollIs(Stage &stage, RollDice::Stage there) {
  ASSERT_TRUE(stage.framesUntil([&] { return stage.shows.roll().stage() == there; }));
}
} // namespace

// What a press does to a roll. Before its number: a tap or a click nothing, as
// ever, and B goes straight to the number, whatever the dice are doing. While
// the number shows: any press on with the game at once, but not in its first
// quarter of a second (it was pressed for the dice), so the number's always
// seen; and nothing left for a press once it's gone
TEST(GameShowsTest, APressNeverTakesARollsNumberAwayUnseen) {
  using Dice = RollDice::Stage;
  for (const Dice from : {Dice::Rolling, Dice::Resting, Dice::Leaving, Dice::Showing}) {
    const int at = static_cast<int>(from);
    Stage stage;
    throwTheDice(stage);
    untilRollIs(stage, from);
    // (a tap: nothing, the roll as it was)
    EXPECT_FALSE(stage.shows.goOnFromRoll()) << at;
    EXPECT_EQ(stage.shows.roll().stage(), from) << at;
    // (B: the number, from its start)
    stage.shows.skip(true);
    const double numberAt = stage.now;
    EXPECT_EQ(stage.shows.roll().stage(), Dice::Showing) << at;
    EXPECT_EQ(stage.heard(SoundMoment::RollResult).size(), 1u) << at;
    // (B and taps hammered: the number stays till it's been seen)
    while (stage.now - numberAt < GameShows::kSecondsRollSeen - 2 * kFrame) {
      stage.frame();
      stage.shows.skip(true);
      EXPECT_FALSE(stage.shows.goOnFromRoll()) << at;
      ASSERT_EQ(stage.shows.roll().stage(), Dice::Showing) << at << " at " << stage.now - numberAt;
      EXPECT_TRUE(stage.rolled.empty()) << at;
    }
    stage.framesFor(3 * kFrame);
    EXPECT_TRUE(stage.shows.goOnFromRoll()) << at;
    stage.frame();
    EXPECT_EQ(stage.rolled.size(), 1u) << at;
    EXPECT_FALSE(stage.shows.goOnFromRoll()) << at; // (going: a press is for what's next)
    stage.framesFor(RollDice::kSecondsGoing + 2 * kFrame);
    EXPECT_TRUE(stage.shows.roll().idle()) << at;
    EXPECT_EQ(stage.rolled.size(), 1u) << at;
    EXPECT_EQ(stage.heard(SoundMoment::RollResult).size(), 1u) << at;
    for (const ShowLog::Entry &dice : stage.entries(ShowKind::Dice))
      EXPECT_TRUE(ShowLog::asked(dice.cut())) << at;
  }
}

// ...and unpressed it stays its whole time at each pace, B's quarter second
// real time at every one of them
TEST(GameShowsTest, ARollsNumberStaysToBeRead) {
  for (const Animations pace : {Animations::Full, Animations::Quick}) {
    Stage stage;
    stage.shows.setAnimations(pace);
    throwTheDice(stage);
    untilRollIs(stage, RollDice::Stage::Showing);
    const double from = stage.now;
    stage.framesFor(GameShows::kSecondsRollSeen - 2 * kFrame);
    EXPECT_FALSE(stage.shows.goOnFromRoll());
    untilRollIs(stage, RollDice::Stage::Going);
    EXPECT_NEAR(stage.now - from, RollDice::kSecondsShowing / rateOf(pace), 1.5 * kFrame);
    EXPECT_EQ(stage.rolled.size(), 1u);
  }
}

// A view opened over the number (Show resources) pauses it, and its taps are
// the view's; closed, the number's still there, and the next press goes on
TEST(GameShowsTest, AViewOpenOverARollsNumberKeepsIt) {
  Stage stage(true);
  BottomScreen screen(256, 192);
  stage.shows.setBottomScreen(&screen);
  throwTheDice(stage);
  untilRollIs(stage, RollDice::Stage::Showing);
  stage.framesFor(0.1);
  screen.tap(10, 10, std::nullopt); // (Show resources)
  stage.framesFor(3);
  ASSERT_EQ(screen.info(), BottomScreen::Info::Resources);
  EXPECT_FALSE(stage.shows.goOnFromRoll());
  EXPECT_EQ(stage.shows.roll().stage(), RollDice::Stage::Showing);
  screen.tap(10, 10, std::nullopt);
  stage.frame();
  EXPECT_EQ(stage.shows.roll().stage(), RollDice::Stage::Showing);
  // (nor behind the pause menu)
  stage.shows.setInGame(false);
  EXPECT_FALSE(stage.shows.goOnFromRoll());
  stage.shows.setInGame(true);
  EXPECT_TRUE(stage.shows.goOnFromRoll());
  stage.framesFor(RollDice::kSecondsGoing + 2 * kFrame);
  // (its end asked for: no show cut short)
  EXPECT_EQ(stage.entries(ShowKind::Dice).back().cut(), ShowLog::Cut::SkipPressed);
}

// B while the dice roll: straight to the number, and only its sound (no
// knocks for the bounces skipped)
TEST(GameShowsTest, BPlaysOnlyTheSkippedShowsEnding) {
  Stage stage;
  throwTheDice(stage);
  stage.framesFor(0.1);
  const std::size_t knocksBefore = stage.heard(SoundMoment::DiceKnock).size();
  ASSERT_TRUE(stage.shows.skippable());
  stage.shows.skip(true);
  ASSERT_EQ(stage.heard(SoundMoment::RollResult).size(), 1u);
  EXPECT_NEAR(stage.heard(SoundMoment::RollResult)[0].at, stage.now, 1e-6); // (at once)
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.rolled.empty(); }));
  EXPECT_EQ(stage.heard(SoundMoment::DiceKnock).size(), knocksBefore);
  EXPECT_EQ(stage.heard(SoundMoment::RollResult).size(), 1u);
}

// A card played: flipped as it turns over, a moment into its show; at
// Animations Quick, at the quicker time (half as far in)
TEST(GameShowsTest, QuickSoundsAtTheQuickerTimes) {
  double into[2] = {};
  for (const Animations pace : {Animations::Full, Animations::Quick}) {
    Stage stage;
    stage.shows.setAnimations(pace);
    stage.arrive(TestTables::snapshotWith(mainPart(1)));
    stage.frame();
    stage.arrive(TestTables::snapshotWith(mainPart(1), {kEnforcerPlayed}));
    ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
    const auto flips = stage.heard(SoundMoment::CardFlip);
    ASSERT_EQ(flips.size(), 1u);
    EXPECT_EQ(flips[0].show, ShowKind::CardPlay);
    const auto plays = stage.entries(ShowKind::CardPlay);
    ASSERT_EQ(plays.size(), 1u);
    into[pace == Animations::Quick ? 1 : 0] = flips[0].at - plays[0].startedAt;
  }
  EXPECT_NEAR(into[0], CardPlayShow::kSecondsUp * 0.3, 2 * kFrame);
  EXPECT_NEAR(into[1], into[0] / 2, 2 * kFrame);
}

// Your turn: its banner's sweep, and as its words come in a figure rising
// on the instrument's note, a beat apart, in line with the banner; a bot's
// turn, only the sweep
TEST(GameShowsTest, YourTurnSoundsAsItsBannerComesIn) {
  Stage stage(true);
  stage.arrive(TestTables::snapshotWith(mainPart(1)));
  stage.framesFor(0.1);
  stage.arrive(TestTables::snapshotWith(mainPart(0)));
  ASSERT_TRUE(
      stage.framesUntil([&] { return !stage.shows.banner().showing(stage.shows.gameNow()); }));
  const auto figure = stage.heard(SoundMoment::YourTurn);
  ASSERT_EQ(figure.size(), kYourTurnSteps.size());
  EXPECT_LT(figure[0].pitch, figure[1].pitch);
  EXPECT_NEAR(figure[1].at - figure[0].at, kYourTurnBeat, 2 * kFrame);
  const auto banners = stage.entries(ShowKind::Banner);
  ASSERT_FALSE(banners.empty());
  EXPECT_GT(figure[0].at, banners.back().startedAt + ScratchPadd::Banner::kWordsInAfter);
  EXPECT_LT(figure[1].at, banners.back().startedAt + ScratchPadd::Banner::seconds() / 2);
  stage.arrive(TestTables::snapshotWith(mainPart(1)));
  stage.framesFor(4);
  EXPECT_EQ(stage.heard(SoundMoment::YourTurn).size(), kYourTurnSteps.size());
  EXPECT_TRUE(soundsOutOfLine(stage.log, stage.soundLog, kFrame).empty());
}

namespace {
// The game in its main part with a ship of `owner`'s on a corner
State withAShip(int turn, int owner, Corner corner) {
  State state = mainPart(turn);
  state.ships.push_back(Ship{owner, Hex{}, false, corner});
  return state;
}
} // namespace

// A find's close-up takes time to draw (tenths of a second on a DS): its
// show starts once it's drawn, so its lift off the board is seen from its
// start at every pace, its sound with it, the game held all along; B on
// the very next frame takes it to its end, and Animations Off skips it
TEST(GameShowsTest, AFindsLiftIsSeenHoweverLongItsCloseUpTakes) {
  constexpr double kDrawing = 0.4;
  const Corner from{{0, 0}, 0}, to{{0, 1}, 0};
  State flown = withAShip(0, 0, to);
  for (Planet &planet : flown.planets)
    if (!planet.flipped && planet.homeOf < 0) {
      planet.flipped = true;
      planet.kind = PlanetKind::GasGiant;
      planet.number = 6;
      break;
    }
  for (const Animations pace : {Animations::Full, Animations::Quick, Animations::Off}) {
    for (const bool pressB : {false, true}) {
      Stage stage(true);
      stage.shows.setAnimations(pace);
      int drawn = 0;
      stage.shows.setHooks(
          {.hold = {}, .play = {}, .diceRolled = {}, .closeUpTile = [&](Art::Face) {
             ++drawn;
             stage.now += kDrawing;
             return true;
           }});
      stage.arrive(TestTables::snapshotWith(withAShip(0, 0, from)));
      stage.framesFor(0.1);
      stage.arrive(TestTables::snapshotWith(flown));
      ASSERT_TRUE(stage.framesUntil([&] { return drawn == 1; }));
      EXPECT_TRUE(stage.shows.holding());
      // (the next frame, the drawing's time gone by: still on the board; or
      // with Animations Off, over)
      stage.frame();
      if (pace == Animations::Off) {
        EXPECT_FALSE(stage.shows.discovery().waiting());
        continue;
      }
      EXPECT_TRUE(stage.shows.holding());
      const auto first = stage.shows.discovery().moment(stage.shows.showsNow());
      ASSERT_TRUE(first.has_value());
      EXPECT_NEAR(first->up, 0, 0.01);
      if (pressB) {
        stage.shows.skip(true);
        stage.frame();
        EXPECT_FALSE(stage.shows.discovery().waiting());
        continue;
      }
      const double began = stage.now;
      int lifting = 0;
      ASSERT_TRUE(stage.framesUntil([&] {
        const auto m = stage.shows.discovery().moment(stage.shows.showsNow());
        lifting += m && m->up > 0.05f && m->up < 0.95f ? 1 : 0;
        return !m || m->turn > 0;
      }));
      EXPECT_GE(lifting, 8);
      const auto lifts = stage.heard(SoundMoment::CardFlip);
      ASSERT_FALSE(lifts.empty());
      const double rate = rateOf(pace);
      EXPECT_NEAR(lifts.front().at, began + Discovery::kSecondsLiftsOff / rate, 2 * kFrame);
      ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
      EXPECT_EQ(drawn, 1);
    }
  }
}

// A banner arriving in the frame between a find's close-up drawn and its
// show starting waits behind it, and each is seen (each waiting for the
// other would have stopped the game)
TEST(GameShowsTest, ABannerComingAsAFindsCloseUpIsDrawnWaitsForIt) {
  Stage stage(true);
  int drawn = 0;
  stage.shows.setHooks({.hold = {}, .play = {}, .diceRolled = {}, .closeUpTile = [&](Art::Face) {
                          ++drawn;
                          stage.now += 0.4;
                          return true;
                        }});
  const Corner corner{{0, 0}, 0};
  State found = withAShip(0, 0, corner);
  stage.arrive(TestTables::snapshotWith(found));
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
  for (Planet &planet : found.planets)
    if (!planet.flipped && planet.homeOf < 0) {
      planet.flipped = true;
      planet.kind = PlanetKind::GasGiant;
      planet.number = 6;
      break;
    }
  stage.arrive(TestTables::snapshotWith(found));
  ASSERT_TRUE(stage.framesUntil([&] { return drawn == 1; }));
  found.turn = 1;
  stage.arrive(TestTables::snapshotWith(found));
  EXPECT_FALSE(stage.shows.banner().moving(stage.shows.gameNow()));
  stage.frame();
  EXPECT_TRUE(stage.shows.discovery().moving(stage.shows.showsNow()));
  EXPECT_FALSE(stage.shows.banner().moving(stage.shows.gameNow()));
  EXPECT_TRUE(
      stage.framesUntil([&] { return stage.shows.banner().moving(stage.shows.gameNow()); }));
  EXPECT_FALSE(stage.shows.discovery().waiting());
  EXPECT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
}

namespace {
// The game with `finds` more tiles turned over
State withFinds(State state, int finds = 1) {
  for (Planet &planet : state.planets)
    if (finds > 0 && !planet.flipped && planet.homeOf < 0) {
      planet.flipped = true;
      planet.kind = PlanetKind::GasGiant;
      planet.number = 6;
      --finds;
    }
  return state;
}

// Close-ups that take `seconds` to draw, each counted
void drawCloseUps(Stage &stage, int &drawn, double seconds = 0.4) {
  stage.shows.setHooks({.hold = {},
                        .play = {},
                        .diceRolled = {},
                        .closeUpTile = [&stage, &drawn, seconds](Art::Face) {
                          ++drawn;
                          stage.now += seconds;
                          return true;
                        }});
}
} // namespace

// B pressed while a find's close-up is drawn, so handled before the next
// frame (the find not moving yet): it's the find B skips, to its end, not
// B's ordinary job; the next find is still to come
TEST(GameShowsTest, BAsAFindsCloseUpIsDrawnSkipsIt) {
  Stage stage(true);
  int drawn = 0;
  drawCloseUps(stage, drawn);
  const State before = withAShip(0, 0, {{0, 0}, 0});
  stage.arrive(TestTables::snapshotWith(before));
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
  stage.arrive(TestTables::snapshotWith(withFinds(before, 3)));
  // (the second: nothing else on the board moves any more)
  ASSERT_TRUE(stage.framesUntil([&] { return drawn == 2; }));
  ASSERT_FALSE(stage.shows.piecesMoving());
  ASSERT_FALSE(stage.shows.discovery().moving(stage.shows.showsNow()));
  const Hex second = stage.shows.discovery().current()->hex;
  EXPECT_TRUE(stage.shows.skippable());
  stage.shows.skip(true);
  stage.frame();
  ASSERT_NE(stage.shows.discovery().current(), nullptr);
  EXPECT_NE(stage.shows.discovery().current()->hex, second);
  // (the third: seen whole)
  ASSERT_TRUE(stage.framesUntil([&] { return drawn == 3; }));
  stage.frame();
  const double began = stage.now;
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.discovery().waiting(); }));
  EXPECT_NEAR(stage.now - began, Discovery::kSeconds, 2 * kFrame);
  EXPECT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
}

// Your cards gained wait for the finds, all of them: not shown in the
// frame a find's close-up is drawn, nor in the one between two finds
TEST(GameShowsTest, YourCardsWaitForEveryFind) {
  Stage stage(true);
  int drawn = 0;
  drawCloseUps(stage, drawn);
  const State before = withAShip(0, 0, {{0, 0}, 0});
  stage.arrive(TestTables::snapshotWith(before));
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
  State after = withFinds(before, 2);
  after.player[0].resources[0] += 1;
  after.ships[0].corner = {{0, 1}, 0};
  stage.arrive(TestTables::snapshotWith(after));
  // (B ends the ship's flight: nothing else plays as the close-up is drawn)
  stage.framesFor(0.1);
  stage.shows.skip(true);
  ASSERT_TRUE(stage.shows.hand().waiting());
  ASSERT_TRUE(stage.framesUntil([&] {
    EXPECT_FALSE(stage.shows.hand().showing(stage.shows.showsNow()) &&
                 stage.shows.discovery().waiting())
        << drawn << " drawn, at " << stage.now;
    return !stage.shows.discovery().waiting();
  }));
  EXPECT_EQ(drawn, 2);
  EXPECT_TRUE(
      stage.framesUntil([&] { return stage.shows.hand().showing(stage.shows.showsNow()); }, 1));
}

// The shows that were silent sound, each with its picture: a ship flying
// (soft, low), a tile turned face up, a home's die spinning, settling and
// back in its place; a bot's home at its quicker pace, yours whole
TEST(GameShowsTest, TheSilentShowsSoundInTime) {
  Stage stage(true);
  const Corner from{{0, 0}, 0}, to{{0, 1}, 0};
  stage.arrive(TestTables::snapshotWith(withAShip(1, 1, from)));
  stage.framesFor(0.1);
  State flown = withAShip(1, 1, to);
  for (Planet &planet : flown.planets)
    if (!planet.flipped && planet.homeOf < 0) {
      planet.flipped = true;
      planet.kind = PlanetKind::GasGiant;
      planet.number = 6;
      break;
    }
  stage.arrive(TestTables::snapshotWith(flown));
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
  ASSERT_EQ(stage.heard(SoundMoment::Flight).size(), 1u);
  EXPECT_EQ(stage.heard(SoundMoment::Flight)[0].show, ShowKind::Pieces);
  EXPECT_TRUE(stage.heard(SoundMoment::Find).empty()); // (its own sound in place of the ping)
  for (const SoundMoment moment : {SoundMoment::PlanetFuel, SoundMoment::GoldRing}) {
    ASSERT_EQ(stage.heard(moment).size(), 1u) << nameOf(moment);
    EXPECT_EQ(stage.heard(moment)[0].show, ShowKind::Discovery);
  }
  EXPECT_EQ(stage.heard(SoundMoment::Seat).size(), 1u); // (the tile laid back down)
  // A bot's home, then yours: each sounding its moments, the bot's quicker
  stage.arrive(TestTables::snapshotWith(flown, {kHomePaysMinerals}));
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
  stage.arrive(TestTables::snapshotWith(withAShip(0, 1, to)));
  stage.arrive(TestTables::snapshotWith(withAShip(0, 1, to), {{0, {Kind::RollHomeDie, 1}}}));
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
  const auto pays = stage.entries(ShowKind::HomePay);
  ASSERT_EQ(pays.size(), 2u);
  EXPECT_NEAR(pays[0].seenSeconds, HomePayShow::kBots.seconds(1), 3 * kFrame);
  EXPECT_NEAR(pays[1].seenSeconds, HomePayShow::kYours.seconds(1), 3 * kFrame);
  for (const SoundMoment moment : {SoundMoment::DieSpin, SoundMoment::DieSettle})
    EXPECT_EQ(stage.heard(moment).size(), 2u) << nameOf(moment);
  EXPECT_EQ(stage.heard(SoundMoment::Seat).size(), 3u);
  EXPECT_TRUE(soundsOutOfLine(stage.log, stage.soundLog, kFrame).empty());
}

// Two planets turned over in one move: one after the other, each heard once,
// at any pace; B plays nothing still to come, and the next planet is still
// heard; with Animations Off, neither
TEST(GameShowsTest, EachPlanetTurnedOverIsHeardOnce) {
  State before = mainPart(1), after = before;
  std::vector<PlanetKind> kinds{PlanetKind::IceMoon, PlanetKind::Nebula};
  std::size_t turned = 0;
  for (Planet &planet : after.planets)
    if (!planet.flipped && planet.homeOf < 0 && turned < kinds.size()) {
      planet.flipped = true;
      planet.kind = kinds[turned++];
      planet.number = 8;
    }
  ASSERT_EQ(turned, kinds.size());
  enum class How : std::uint8_t { Whole, Quick, QuickestBots, Skipped, Off };
  for (const How how : {How::Whole, How::Quick, How::QuickestBots, How::Skipped, How::Off}) {
    SCOPED_TRACE(static_cast<int>(how));
    Stage stage;
    stage.shows.setAnimations(how == How::Off                                 ? Animations::Off
                              : how == How::Quick || how == How::QuickestBots ? Animations::Quick
                                                                              : Animations::Full);
    if (how == How::QuickestBots)
      stage.shows.setBots(Bots::Quick);
    stage.arrive(TestTables::snapshotWith(before));
    stage.framesFor(0.1);
    stage.arrive(TestTables::snapshotWith(after));
    if (how == How::Skipped) {
      ASSERT_TRUE(
          stage.framesUntil([&] { return !stage.heard(SoundMoment::PlanetWater).empty(); }));
      stage.shows.skip(true);
    }
    ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
    const auto water = stage.heard(SoundMoment::PlanetWater),
               crystals = stage.heard(SoundMoment::PlanetCrystals),
               rings = stage.heard(SoundMoment::GoldRing);
    const std::size_t each = how == How::Off ? 0 : 1;
    ASSERT_EQ(water.size(), each);
    ASSERT_EQ(crystals.size(), each);
    EXPECT_EQ(rings.size(), how == How::Skipped ? 1u : 2 * each); // (the first's, cut short)
    EXPECT_TRUE(stage.heard(SoundMoment::Find).empty());
    if (each) {
      EXPECT_LT(water[0].at, crystals[0].at);
      EXPECT_GT(rings.back().at, crystals[0].at); // (after its planet's)
    }
    EXPECT_TRUE(soundsOutOfLine(stage.log, stage.soundLog, kFrame).empty());
  }
}

namespace {
// `state` with the next planet no one has seen turned over, a `kind` whose
// number has the ring of gold
State withAPlanet(State state, PlanetKind kind) {
  const auto next = std::ranges::find_if(
      state.planets, [](const Planet &planet) { return !planet.flipped && planet.homeOf < 0; });
  if (next != state.planets.end()) {
    next->flipped = true;
    next->kind = kind;
    next->number = 8;
  }
  return state;
}
} // namespace

// Of the planets a device missed while it was away, none is heard: one whose
// sound's still going as the rest come in ends there, with its show, and those
// left out never start, before the last roll or after it
TEST(GameShowsTest, BetweenDevicesFarBehindNoPlanetMissedIsHeard) {
  Stage stage(true);
  std::vector<ScratchPadd::Audio::PlaySound> plays;
  std::vector<ScratchPadd::Audio::StopTagged> stops;
  stage.sounds.setSend([&](const auto &play) { plays.push_back(play); });
  stage.sounds.setSendStop([&](const auto &stop) { stops.push_back(stop); });
  stage.arrive(fromTheHost(mainPart(1)));
  stage.framesFor(3);
  const State seen = withAPlanet(mainPart(1), PlanetKind::IceMoon),
              missedOne = withAPlanet(seen, PlanetKind::Nebula),
              missedLast = withAPlanet(missedOne, PlanetKind::GasGiant);
  stage.arrive(fromTheHost(seen));
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.heard(SoundMoment::PlanetWater).empty(); }));
  ASSERT_FALSE(plays.empty());
  const std::uint32_t water = plays.back().tag;
  ASSERT_NE(water, 0u);
  EXPECT_TRUE(stops.empty());
  std::vector<TableSnapshot> missed = turnsMissed(8, seen);
  for (std::size_t i = 4; i < missed.size(); ++i)
    missed[i].state.planets = missedOne.planets;
  State after = missed.back().state;
  after.planets = missedLast.planets;
  missed.push_back(fromTheHost(after, {{after.turn, {Kind::RevealPlanet}}}));
  for (const TableSnapshot &one : missed)
    stage.arrive(one);
  stage.frame();
  EXPECT_FALSE(stage.shows.discovery().waiting());
  ASSERT_EQ(stops.size(), 1u);
  EXPECT_EQ(stops[0].tag, water);
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
  EXPECT_EQ(stage.shows.latest()->state, missed.back().state);
  EXPECT_EQ(stage.heard(SoundMoment::RollResult).size(), 1u); // (the last roll, shown as usual)
  EXPECT_EQ(stage.heard(SoundMoment::PlanetWater).size(), 1u);
  for (const SoundMoment moment : {SoundMoment::PlanetCrystals, SoundMoment::PlanetFuel,
                                   SoundMoment::GoldRing, SoundMoment::Find})
    EXPECT_TRUE(stage.heard(moment).empty()) << nameOf(moment);
  EXPECT_EQ(stops.size(), 1u);
}

// A roll with a planet before it and one after: the dice's warp and the planets'
// sounds never run together, each over before the next starts. And a press that
// goes on from the roll's number does nothing to a planet's sound: nothing while
// one's going, and the one after the roll starts by itself, once, and isn't cut
TEST(GameShowsTest, BetweenDevicesARollAndThePlanetsRoundItSoundApart) {
  const auto seconds = [](SoundMoment moment) {
    const SoundCue &cue = cueOf(moment);
    return GameSoundSamples::seconds(*GameSoundSamples::find(cue.sound)) / cue.pitch;
  };
  for (const Animations pace : {Animations::Full, Animations::Quick}) {
    for (const bool pressed : {false, true}) {
      SCOPED_TRACE(std::string(pace == Animations::Full ? "full" : "quick") +
                   (pressed ? ", pressed" : ""));
      Stage stage(true);
      stage.shows.setAnimations(pace);
      int stops = 0;
      stage.sounds.setSendStop([&](const ScratchPadd::Audio::StopTagged &) { ++stops; });
      stage.arrive(fromTheHost(mainPart(1)));
      stage.framesFor(3);
      const State first = withAPlanet(mainPart(1), PlanetKind::IceMoon),
                  second = withAPlanet(first, PlanetKind::Nebula);
      stage.arrive(fromTheHost(first));
      stage.arrive(fromTheHost(first, {{1, {Kind::Roll, 2, 3}}}));
      stage.arrive(fromTheHost(second, {{1, {Kind::RevealPlanet}}}));
      ASSERT_TRUE(
          stage.framesUntil([&] { return !stage.heard(SoundMoment::PlanetWater).empty(); }));
      EXPECT_FALSE(stage.shows.goOnFromRoll()); // (no number to go on from)
      stage.frame();
      EXPECT_EQ(stops, 0);
      untilRollIs(stage, RollDice::Stage::Showing);
      const int before = stops;
      if (pressed) {
        stage.framesFor(GameShows::kSecondsRollSeen + 2 * kFrame);
        EXPECT_TRUE(stage.shows.goOnFromRoll());
        EXPECT_TRUE(stage.heard(SoundMoment::PlanetCrystals).empty());
      }
      ASSERT_TRUE(stage.framesUntil([&] { return !stage.shows.holding(); }));
      EXPECT_EQ(stops, before); // (played out before their show was over)
      const auto water = stage.heard(SoundMoment::PlanetWater),
                 warp = stage.heard(SoundMoment::DiceWarp),
                 crystals = stage.heard(SoundMoment::PlanetCrystals),
                 rings = stage.heard(SoundMoment::GoldRing);
      ASSERT_EQ(water.size(), 1u);
      ASSERT_EQ(warp.size(), 1u);
      ASSERT_EQ(crystals.size(), 1u);
      ASSERT_EQ(rings.size(), 2u);
      EXPECT_LT(rings[0].at + seconds(SoundMoment::GoldRing), warp[0].at);
      EXPECT_LT(warp[0].at + seconds(SoundMoment::DiceWarp), crystals[0].at);
      EXPECT_TRUE(soundsOutOfLine(stage.log, stage.soundLog, kFrame).empty());
    }
  }
}

// Animations Off: only the results sound (the roll), not the shows' small
// sounds (the throw, the knocks, a card's flip); touches always
TEST(GameShowsTest, AnimationsOffSoundsOnlyTheResults) {
  Stage stage;
  stage.shows.setAnimations(Animations::Off);
  throwTheDice(stage);
  ASSERT_TRUE(stage.framesUntil([&] { return !stage.rolled.empty(); }));
  stage.arrive(TestTables::snapshotWith(mainPart(1), {kEnforcerPlayed}));
  stage.framesFor(3);
  EXPECT_EQ(stage.heard(SoundMoment::RollResult).size(), 1u);
  EXPECT_TRUE(stage.heard(SoundMoment::DiceThrow).empty());
  EXPECT_TRUE(stage.heard(SoundMoment::DiceKnock).empty());
  EXPECT_TRUE(stage.heard(SoundMoment::DiceWarp).empty());
  EXPECT_TRUE(stage.heard(SoundMoment::CardFlip).empty());
  stage.shows.answerTouch(true);
  ASSERT_EQ(stage.heard(SoundMoment::No).size(), 1u);
  EXPECT_NEAR(stage.heard(SoundMoment::No)[0].at, stage.now, 1e-6); // (at once)
}
