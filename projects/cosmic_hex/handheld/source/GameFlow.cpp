// ScreenPadd's game flow: each new state from the table handed to the
// shows (GameShows: what it sets going), what the shows ask of the app
// (their hooks), starting and stopping games (ScreenFlow's steps), and
// the win
#include "ScreenPadd.hpp"

#include <CosmicHex/Handheld/Platform.hpp>

#include <utility>
#include <vector>

namespace CosmicHex::Handheld::App {

// A new state from the table: its shows started (GameShows::arrive), the
// stage and the touch panel drawn again
void ScreenPadd::onSnapshot(const TableSnapshot &snapshot) {
  shows_.setNow(Clock::now());
  shows_.setInGame(flow_.screen() == ScreenFlow::Screen::Game);
  shows_.arrive(snapshot);
  touchDirty_ = true;
}

// What the shows ask of the app: the table held or let go, a move made,
// the dice's faces sent; pictures drawn sharp before they're shown big
void ScreenPadd::hookShows() {
  shows_.setHooks({
      .hold = [this](bool held) { send(SetHold{held}); },
      .play = [this](const CosmicHex::Action &move) { send(PlayMove{move}); },
      .diceRolled = [this](int first, int second) { send(DiceRolled{first, second}); },
      .closeUpTile = [this](CosmicHex::Art::Face face) { return closeUpTile(face); },
      .tipsSeen = [this](const Tips &tips) { menus_.keepTips(tips); },
      .takeConsole = [this] { send(TakeConsole{}); },
#ifdef COSMIC_HEX_DESKTOP
      // (a desktop's dice rolled on the board: the table laid there, its
      // pieces in their way)
      .diceObstacles = [this](GameShows::Thrown thrown) { return diceObstacles(thrown); },
#endif
  });
}

// What a step of the flow asks for: stop the game, start one (as the setup
// has it), hold or release it, or end the app
void ScreenPadd::apply(const ScreenFlow::Step &step) {
  if (step.changed)
    touchDirty_ = true;
  if (step.quit)
    quitting_ = true;
  if (step.stopGame) {
    send(StopGame{});
    shows_.stopGame();
    selected_.reset();
    cursor_ = 0;
  }
  if (step.leaveTable)
    askTable(LeaveTable{});
  if (step.startGame)
    startGame();
  shows_.setInGame(flow_.screen() == ScreenFlow::Screen::Game);
  if (step.holdChanged)
    shows_.holdFor(GameShows::Hold::Menu, step.holdGame);
  if (step.changed)
    menus_.screenChanged();
  if (flow_.screen() != ScreenFlow::Screen::Won)
    results_.close(); // (its cards' memory, for the next game)
}

void ScreenPadd::startGame() {
  // (from the setup: the board comes down to the game's view, and the
  // touch panel fades from the menu to the map)
  if (flow_.screen() == ScreenFlow::Screen::Game) {
    descentStarted_ = Clock::now();
    fadeFromMenu_ = true;
    fading_ = false; // (the map drawn once, at the fade's first frame)
  }
  if constexpr (kThisPlatform.network)
    if (flow_.networked()) {
      startNetworkedGame();
      return;
    }
  const StartMenu &setup = menus_.setup();
  const bool play = !setup.watching();
  touchDirty_ = true;
  const Seating seating = menus_.seating();
  PlayerNames names = PlayerNames::forGame(
      seating, static_cast<std::uint64_t>(Clock::now().time_since_epoch().count()));
  if (bottomScreen_)
    bottomScreen_->setNames(names);
  CosmicHex::Cast cast = names.cast();
  shows_.setNow(Clock::now());
  shows_.setTips(menus_.tips()); // (the first-time tips, as the card has them)
  shows_.startGame(play, std::move(names), descentStarted_.has_value());
  send(StartGame{.seats = seating.seats,
                 .players = setup.players(),
                 .board = setup.boardItself(),
                 .finishRound = setup.finishRound(),
                 .seatBonus = setup.seatBonus(),
                 .cast = std::move(cast),
                 .held = descentStarted_.has_value(),
                 .bots = menus_.bots()});
}

// What the menus ask of a table between devices, sent to it (a console
// without a network has none: its program leaves this out)
void ScreenPadd::askTable(const TableAsk &ask) {
  if constexpr (kThisPlatform.network)
    std::visit([this](const auto &message) { send(message); }, ask);
}

// A game between devices, as its host started it: everyone's names in the
// roll's order, yours the seat it gave this device. Its table (the NetPlay
// padds) sends each state as you see it; nothing to start here
void ScreenPadd::startNetworkedGame() {
  touchDirty_ = true;
  const TableNews &news = menus_.news();
  PlayerNames names = PlayerNames::ofTable(news.players, news.names, news.people, news.you);
  if (bottomScreen_)
    bottomScreen_->setNames(names);
  shows_.setNow(Clock::now());
  shows_.setTips(menus_.tips());
  shows_.startGame(true, std::move(names), descentStarted_.has_value());
}

// Someone's won: their ships (and, if fewer than three, more from their
// colonies) fly round above the board (WinCelebration), then the results;
// straight to the results when animations are off
void ScreenPadd::celebrate(const State &state) {
  if (menus_.animations() == Animations::Off) {
    showResults();
    return;
  }
  shows_.celebrate(state);
}

// Each frame: someone won, as the shows have the game (one between devices can
// have been won already behind a roll they're still showing): their ships fly
// round above the board; once that's over (or skipped), the results, with who
// (ScreenFlow's Won)
void ScreenPadd::updateCelebration() {
  if (const auto &latest = shows_.latest(); latest && latest->state.winner >= 0 &&
                                            !shows_.celebrating() &&
                                            flow_.screen() == ScreenFlow::Screen::Game) {
    celebrate(latest->state);
  } else if (shows_.celebrationOver()) {
    shows_.endCelebration();
    showResults();
  }
}

// The results on the touch panel (ResultsScreen: the points by where they
// came from, the hidden Charters turned over), who won over the title on
// the stage; on to the title from there (TouchPanel.cpp)
void ScreenPadd::showResults() {
  if (shows_.latest())
    results_.open(shows_.latest()->state, shows_.names(), now(), menus_.animations());
  apply(flow_.on(ScreenFlow::Event::GameWon));
  touchDirty_ = true;
}

} // namespace CosmicHex::Handheld::App
