#include <CosmicHex/Handheld/GameShows.hpp>

#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/CardChoices.hpp>
#include <CosmicHex/Handheld/DiceExits.hpp>
#include <CosmicHex/Handheld/Palette.hpp>
#include <CosmicHex/Handheld/PlatformProfile.hpp>
#include <CosmicHex/Handheld/WaitingWords.hpp>
#include <ScratchPadd/Motion/Motion.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <string>
#include <utility>

namespace CosmicHex::Handheld {

GameShows::GameShows(float stageWidth, RealClock::time_point start)
    : now_(start), lastFrame_(start), gameClock_(start), showClock_(start), camera_(start),
      roll_(kThisPlatform.diceStep, kThisPlatform.mostDiceSteps), banner_(stageWidth) {}

void GameShows::setAnimations(Animations animations) {
  animations_ = animations;
  pace(pacedTurn_);
}

void GameShows::setBots(Bots bots) {
  bots_ = bots;
  pace(pacedTurn_);
}

// (a bot's turn: every show it brings, its pieces, its dice and its
// banners quicker, the user's; changed as the turn does, so each clock
// runs on from where it was)
void GameShows::pace(int turn) {
  pacedTurn_ = turn;
  // (the start's who goes first is everyone's: at your pace)
  const bool starting = game_.comingDown || game_.lookingSince.has_value() || firstRoll_.on();
  const bool botsTurn = !starting && !names_.isPerson(turn);
  botsTurn_ = botsTurn;
  const double rate = rateOf(animations_) * (botsTurn ? rateOf(bots_) : 1);
  gameClock_.setRate(rate, now_);
  showClock_.setRate(rate, now_);
}

// ------------------------------------------------------------- A game

void GameShows::startGame(bool playing, PlayerNames names, bool comingDown) {
  stopGame();
  playing_ = playing;
  names_ = std::move(names);
  you_ = names_.person();
  game_.comingDown = comingDown;
  pace(0);
  game_.holds = comingDown ? static_cast<std::uint8_t>(Hold::Start) : 0;
  if (sounds_)
    sounds_->playMusic(Tune::Game);
}

// (every show and hold of the last game gone: a new game starts clean)
void GameShows::stopGame() {
  game_ = PerGame();
  camera_.stop();
  roll_.stop();
  thrownSeed_ = 0; // (between devices the next game's first roll can have the same)
  banner_.stop();
  firstRoll_.stop();
  tips_.clear();
  if (bottomScreen_) {
    bottomScreen_->setTip(std::nullopt);
    bottomScreen_->lookAway(); // (a view left open: followInfo closes it)
    bottomScreen_->setWaitingFor(0);
  }
}

void GameShows::boardDown() {
  game_.comingDown = false;
  game_.lookingSince = now_;
}

// After the board comes down: who goes first, fading in over it (the
// user's: a moment to look at the board first); each player's die, those
// tied rolling again, until A or it's done; then the game goes on. (One
// under way, joined again: that was long ago, so straight on)
void GameShows::startFirstRoll() {
  game_.lookingSince.reset();
  if (game_.latest && game_.latest->underWay) {
    endFirstRoll();
    return;
  }
  if (inGame_ && game_.latest)
    firstRoll_.start(game_.latest->firstRoll,
                     static_cast<std::uint64_t>(now_.time_since_epoch().count()),
                     kThisPlatform.diceStep, showsNow(), diceObstacles(Thrown::WhoGoesFirst));
}

void GameShows::hurryFirstRoll() {
  firstRoll_.hurry(showsNow());
  if (firstRoll_.done(showsNow()))
    endFirstRoll();
}

namespace {
// Whether the start's placing is on (a home, a ship, the ship's first move)
bool placing(Phase phase) {
  return phase == Phase::PlaceColony || phase == Phase::PlaceShip || phase == Phase::StartMove;
}
} // namespace

void GameShows::endFirstRoll() {
  firstRoll_.stop();
  pace(pacedTurn_); // (the start over: the turn's own pace)
  if (inGame_)
    holdFor(Hold::Start, false);
  if (!game_.latest)
    return;
  const State &state = game_.latest->state;
  // (with starting hands to deal, the placing's banner waits for the deal)
  if (placing(state.phase) || !game_.latest->underWay) {
    if (state.phase != Phase::StartCardsDraw)
      startPlacingBanner(state);
    return;
  }
  // (a game under way, joined: whose turn it is)
  if (state.finalRound && sounds_)
    sounds_->playMusic(Tune::FinalRound);
  if (state.winner < 0)
    startTurnBanner(*game_.latest);
}

// A game under way joined, its screens not in it yet: its board coming down,
// then looked at. What comes meanwhile waits
bool GameShows::comingIn() const {
  return held(Hold::Start) && game_.latest && game_.latest->underWay;
}

// ---------------------------------------------------------- A new state

namespace {
// The moves just made, in words (what a show starting now came with)
std::string movesOf(const TableSnapshot &snapshot) {
  std::string words;
  const std::size_t n = std::min(snapshot.played.size(), snapshot.lastMoves.size());
  for (std::size_t i = snapshot.lastMoves.size() - n; i < snapshot.lastMoves.size(); ++i)
    words += (words.empty() ? "" : " / ") + snapshot.lastMoves[i];
  return words;
}

// The host's rolls among these moves
std::ptrdiff_t hostRollsIn(const TableSnapshot &snapshot) {
  if (!snapshot.hostRolls)
    return 0;
  return std::ranges::count_if(snapshot.played, [](const TableGame::Played &move) {
    return move.action.kind == Action::Kind::Roll;
  });
}
// The roll they bring, its dice to throw and its number to show before the rest
// is taken: the first of them, as the host has just made it. (Those a device
// missed while it was away come behind other moves, all in one state, which
// tells them: SeatTable::takeSnapshot gives the last its own)
std::optional<std::pair<int, int>> rollBrought(const TableSnapshot &snapshot) {
  if (hostRollsIn(snapshot) != 1 || snapshot.played.front().action.kind != Action::Kind::Roll)
    return std::nullopt;
  const Action &roll = snapshot.played.front().action;
  return std::pair{roll.a, roll.b};
}
} // namespace

void GameShows::arrive(const TableSnapshot &snapshot) {
  // (back: the words that waited for them off before what they bring)
  if (game_.waitingSaid != 0 && snapshot.waitingFor != game_.waitingSaid)
    endWaitingWords();
  if constexpr (kThisPlatform.network)
    // (rolls missed, come in one state, too: how far behind these screens are
    // is for all that comes with it to say, the next frame)
    if (!game_.kept.empty() || (game_.latest && hostRollsIn(snapshot) > 0)) {
      // (made for you, a bot standing in: Roll's button goes)
      if (game_.latest && yourRollWaits() && bottomScreen_) {
        bottomScreen_->update(game_.latest->state, game_.latest->moves, false, false);
        touchChanged_ = true;
      }
      game_.kept.push_back(snapshot);
      updateHolds();
      return;
    }
  take(snapshot);
}

// The first of those kept taken, those after it a place up
void GameShows::takeFirstKept() {
  const TableSnapshot first = std::move(game_.kept.front());
  game_.kept.erase(game_.kept.begin());
  take(first);
}

// A device far behind the game (kRollsFarBehind): someone back wants to know
// where the game is and whether it's their turn, not to watch every roll they
// missed. So the last of those rolls is shown as usual, and the rest left out:
// the game goes straight to how it was just before that roll, and once its pay
// has shown, to how it was as they came back (takeKept). Any choice of theirs
// before the roll a bot has made, or there'd be no roll after it; one after it
// is in the last of the states, and opens. Behind a view or a menu the game
// stays as they left it till that's closed
void GameShows::catchUp() {
  std::ptrdiff_t rolls = 0;
  auto last = game_.kept.end();
  for (auto one = game_.kept.begin(); one != game_.kept.end(); ++one) {
    rolls += hostRollsIn(*one);
    if (rollBrought(*one))
      last = one;
  }
  if (rolls < kRollsFarBehind || last == game_.kept.end() || last == game_.kept.begin() ||
      game_.youPaused || held(Hold::Start) || held(Hold::Menu) || held(Hold::Info))
    return;
  const auto afterRoll = static_cast<std::size_t>(game_.kept.end() - last) - 1;
  if (log_)
    log_->skipped(false);
  startTurnBanner(takeAsItIs(static_cast<std::size_t>(last - game_.kept.begin())));
  game_.missedAfterRoll = afterRoll;
}

// The first `missed` of those kept gone, but for the last of them: the game as
// it was then, as one joined under way is. Every show and banner still on or to
// come goes, with what the person was about to do; nothing it brings is shown
TableSnapshot GameShows::takeAsItIs(std::size_t missed) {
  const auto end = game_.kept.begin() + static_cast<std::ptrdiff_t>(missed);
  TableSnapshot asItIs = std::move(*std::prev(end));
  asItIs.played.clear();
  const bool finalRoundBegun =
      asItIs.state.finalRound && !(game_.latest && game_.latest->state.finalRound);
  PerGame now;
  now.kept.assign(std::make_move_iterator(end), std::make_move_iterator(game_.kept.end()));
  now.holds = game_.holds;
  now.hud = game_.hud;
  // (gone on from since: none of it theirs to make)
  if (!now.kept.empty()) {
    asItIs.yourMove = asItIs.waitingForDice = false;
    asItIs.moves.clear();
  }
  game_ = std::move(now);
  camera_.release();
  roll_.stop();
  banner_.stop();
  take(asItIs);
  if (finalRoundBegun && sounds_)
    sounds_->playMusic(Tune::FinalRound);
  return asItIs;
}

// Each frame: those kept behind a roll taken in turn, each once what's before
// it has shown and nothing else holds the game, as the table would have waited
// (the host goes on after a while whatever these screens show); a roll's dice
// thrown first, and it's taken as their number has been shown.
//
// It must never wait for something only one of those kept can bring, or these
// screens stop for good, and the game with them at their person's turn. What it
// waits for:
// - Dice, shows, pieces and banners, over in their own time; and the board
//   coming down, a view open and the pause menu, the person's.
// - Not a show that itself waits for the game: a home's die for the star's
//   choice or its next roll, a find for its salvage's picks (stageWaitsForGame:
//   none of the holds is on for it), as those are among the kept.
// - The dice do wait for such a show to be over (shownBeforeRoll). They're only
//   ever thrown for the first kept, all before it taken, and by the rules every
//   choice before a roll is made by then: the home's pay comes before it, and
//   the last turn ended. A roll behind other moves in its state throws none:
//   the choice after it can be among the kept
void GameShows::takeKept() {
  catchUp();
  while (!game_.kept.empty() && !game_.hostRoll && roll_.idle() && !stillShowing()) {
    game_.hostRoll = rollBrought(game_.kept.front());
    if (game_.hostRoll)
      return;
    // (the last roll of a device far behind shown, and the cards it paid you: the
    // rest it missed)
    if (game_.missedAfterRoll > 0 && game_.hand.showing(showsNow()))
      return;
    if (const std::size_t missed = std::exchange(game_.missedAfterRoll, 0); missed > 0) {
      const int turn = pacedTurn_; // (whose it's been)
      const TableSnapshot now = takeAsItIs(missed);
      if (now.state.turn != turn && now.state.winner < 0)
        startTurnBanner(now);
    } else {
      takeFirstKept();
    }
  }
}

void GameShows::take(const TableSnapshot &snapshot) {
  ++statesTaken_;
  tips_.restartWait();
  // (moves made: a choice answered is behind the game now)
  if (!snapshot.played.empty())
    game_.answered.reset();
  if (log_)
    log_->setContext(movesOf(snapshot));
  followHolder(snapshot);
  // (whose turn it is now: the shows it brings at their pace)
  if (snapshot.state.turn != pacedTurn_)
    pace(snapshot.state.turn);
  const bool moved = startMotion(snapshot);
  startBanners(snapshot);
  startShows(snapshot);
  // (a show this brings waits at once while another has the stage: a find
  // waiting for its salvage lets the game go on under it, and a B before
  // the next frame would have taken a home's pay due now for one showing)
  takeTurn(ShowKind::Discovery);
  takeTurn(ShowKind::HomePay);
  takeTurn(ShowKind::CardPlay);
  if (moved)
    game_.motionStarted = gameNow();
  showGains(snapshot);
  noteTurnEnded(snapshot);
  game_.latest = snapshot;
  touchChanged_ = true;
  followOnTouchPanel(snapshot);
  announceTradeAnswer();
  for (const Tip tip : tipMoments(snapshot, yourRollWaits(snapshot)))
    noteTip(tip);
  // (the table held at once for what this brings, before its next move)
  updateHolds();
}

// What moved since the last, animated from now (only when something moves:
// a snapshot that moves nothing, a hold or a choice, leaves what's moving
// going); true if anything did
bool GameShows::startMotion(const TableSnapshot &snapshot) {
  if (!game_.latest)
    return false;
  bool moved = false;
  if (BoardMotion next(game_.latest->state, snapshot.state, &game_.motion); next.anything()) {
    if (log_ && piecesMoving())
      log_->replaced(ShowKind::Pieces);
    closeUp_ = closeUpFor(snapshot, next);
    game_.motion = std::move(next);
    moved = true;
  }
  // Tiles turned over: each shown big on the stage, one after
  // another, once the ship's slide is done (DiscoveryShow)
  // (a person's finds in full, as a home's pay; a bot's lighter)
  const int mover = game_.latest->state.turn;
  game_.discovery.arrived(game_.latest->state, snapshot.state, showsNow() + kSecondsAnimating,
                          names_.isPerson(mover) ? mover : you());
  return moved;
}

// A player's ship flying: close up, if the Zoom setting has it (everyone's,
// or only yours: the person holding the console's), the ship taking off
// once the camera's nearly there; otherwise, or nothing flying, or
// Animations Off, the board's usual move
ShipCloseUp GameShows::closeUpFor(const TableSnapshot &snapshot, const BoardMotion &motion) const {
  const auto ship = motion.flyingShip();
  if (closeUps_ == CloseUps::Off || animations_ == Animations::Off || !ship)
    return ShipCloseUp::none();
  // (a move come while a find shows, as between devices the host goes on
  // after 3 s: the camera doesn't come in under it)
  if (game_.discovery.moving(showsNow()))
    return ShipCloseUp::none();
  for (const TableGame::Played &move : snapshot.played) {
    if (move.action.kind != Action::Kind::Move)
      continue;
    const bool yours = playing_ && move.player == you_;
    if (!yours && closeUps_ == CloseUps::Yours)
      return ShipCloseUp::none();
    // (a bot's turn on Quick: no lead-in, so watching adds no waiting; the
    // camera catches the ship up as it flies)
    const bool leadIn = !(botsTurn_ && bots_ == Bots::Quick);
    return ShipCloseUp::closeUp(camera_.rig().secondsToFrame(motion.shipAt(*ship, 0), kCloseUpTilt),
                                leadIn);
  }
  return ShipCloseUp::none();
}

void GameShows::pickShip(std::optional<ScratchPadd::Scene::Vector3> at) {
  const bool yoursWatched = playing_ && closeUps_ != CloseUps::Off;
  camera_.pick(yoursWatched ? at : std::nullopt);
}

// The ship flying, if it's watched close: where it is, on the board's
// plane under it, and whether it's yet to land (the show camera stays
// close for a moment after it lands: ShowCamera)
std::optional<ShowCamera::Flying> GameShows::flyingClose() const {
  const auto ship = game_.motion.flyingShip();
  if (!game_.latest || !closeUp_.watched || !ship || !piecesMoving())
    return std::nullopt;
  const double elapsed = gameNow() - game_.motionStarted;
  ScratchPadd::Scene::Vector3 at =
      game_.motion.shipAt(*ship, std::min(1.0f, closeUp_.flightAt(elapsed)));
  at.y = 0; // (the board's plane under it)
  return ShowCamera::Flying{.at = at, .landing = closeUp_.sinceLanded(elapsed) < 0};
}

ScratchPadd::Scene::Camera GameShows::boardCamera(const ScratchPadd::Scene::Camera &game) {
  if (!camera_.advance(now_, rateOf(animations_), animations_ == Animations::Off))
    return game;
  return camera_.over(game, flyingClose());
}

namespace {
// Whether these moves deal the starting hands (Settings::startCards)
bool dealsStartingHands(const TableSnapshot &snapshot) {
  return std::ranges::any_of(snapshot.played, [](const TableGame::Played &move) {
    return move.action.kind == Action::Kind::DealStartCard;
  });
}
} // namespace

// The start's placing (whose it is and what, once who goes first is
// shown, and the starting hands once they're dealt), the final round
// begun, or a new turn: its banner
void GameShows::startBanners(const TableSnapshot &snapshot) {
  if (comingIn())
    return; // (whose turn it is by then: endFirstRoll)
  const Phase phase = snapshot.state.phase;
  const bool placing = CosmicHex::Handheld::placing(phase);
  const bool newPlacer = !game_.latest || snapshot.state.turn != game_.latest->state.turn ||
                         phase != game_.latest->state.phase;
  if (placing && newPlacer && dealsStartingHands(snapshot))
    game_.placingBannerAfterDeal = true; // (updateRollPay starts it as the deal ends)
  else if (placing && newPlacer && !firstRoll_.on() && !game_.comingDown && !game_.lookingSince)
    startPlacingBanner(snapshot.state);
  if (game_.latest && snapshot.state.finalRound && !game_.latest->state.finalRound)
    announceFinalRound(snapshot.state);
  if (game_.latest && snapshot.state.turn != game_.latest->state.turn && !placing &&
      snapshot.state.winner < 0)
    startTurnBanner(snapshot);
}

// A new turn: whose (in the final round, their last; yours: the roll's
// prompt follows on the same band when the roll waits for you:
// promptForYourRoll)
void GameShows::startTurnBanner(const TableSnapshot &snapshot) {
  const State &state = snapshot.state;
  const int turn = state.turn;
  const bool yours = you() >= 0 && turn == you();
  const std::string turnWords = state.finalRound ? "LAST TURN" : "TURN";
  // (another person's: the console passed to them, not thought over; unless
  // a bot stands in for them, their device away)
  const bool standsIn = (snapshot.botsFor & (1u << turn)) != 0;
  const char *note = standsIn ? "a bot plays for them" : names_.isPerson(turn) ? "" : "thinking...";
  showBanner(yours ? "YOUR " + turnWords : names_.upperOf(turn) + "'S " + turnWords,
             yours ? "" : note, BoardColours::ofPlayer(turn),
             yours ? AfterWords::YourTurn : AfterWords::Nothing);
}

// Someone has reached the target and the round plays out (finishRound):
// the final round announced, in the moments' amber (the user's review: the
// game's end came unannounced), and its music begun, unless no one has a
// turn left in it
void GameShows::announceFinalRound(const State &state) {
  const int reached = state.turn;
  if (state.winner >= 0 || (reached + 1) % state.players == state.first)
    return;
  if (sounds_)
    sounds_->playMusic(Tune::FinalRound);
  const bool yours = you() >= 0 && reached == you();
  showBanner("FINAL ROUND",
             (yours ? std::string("You") : names_[reached]) + " reached " +
                 std::to_string(CosmicHex::points(state, reached)) + " points",
             Palette::kHighlight);
}

// The shows a move brings: a home's pay, a roll's, a card played, your
// cards dealt, the points bars' outline moving
void GameShows::startShows(const TableSnapshot &snapshot) {
  // A home's pay on its die: after the turn's banner (HomePayShow); a
  // person's in full whoever holds the console (the next person's, the
  // console passed to them meanwhile: its pace the same throughout)
  const int turn = snapshot.state.turn;
  game_.homePay.saw(snapshot.played, snapshot.state, names_.isPerson(turn) ? turn : you(),
                    showsNow() + banner_.remaining(gameNow()));
  // A roll's pay: once the dice are pulled away (RollPayShow)
  if (game_.latest)
    game_.rollPay.saw(snapshot.played, game_.latest->state, showsNow());
  // An action card played, or a Charter revealed: shown big (CardPlayShow)
  game_.cardPlay.saw(snapshot.played, showsNow());
  // Salvage: its picks over its find's tile (SalvageShow)
  game_.salvage.saw(snapshot.played, snapshot.state, you(), showsNow());
  // Your two cards dealt after buying: thrown onto the stage
  const bool keeping = playing_ && snapshot.yourMove && snapshot.state.phase == Phase::KeepContract;
  const auto choice = keeping ? keepChoiceOf(snapshot.state, snapshot.moves) : std::nullopt;
  if (choice)
    game_.dealt.deal(choice->cards, showsNow());
  else
    game_.dealt.stop();
  // A new turn: the points bars' outline moves to its row
  if (game_.latest && snapshot.state.turn != game_.latest->state.turn) {
    outlineFrom_ = game_.latest->state.turn;
    game_.outlineMovedAt = showsNow();
  }
}

// Your cards gained (your hand shown, the new ones dropping in: HandShow),
// and points and badges won (popping in: ScorePops)
void GameShows::showGains(const TableSnapshot &snapshot) {
  // (yours: not across the console being passed, from one person's to another's)
  if (game_.latest && you() >= 0 && game_.latest->viewer == snapshot.viewer) {
    const auto yours = static_cast<std::size_t>(you());
    Resources added{};
    bool any = false;
    for (std::size_t r = 0; r < added.size(); ++r) {
      added[r] = std::max(0, snapshot.state.player[yours].resources[r] -
                                 game_.latest->state.player[yours].resources[r]);
      any = any || added[r] > 0;
    }
    if (any)
      game_.hand.gained(added);
  }
  std::vector<int> points, badges;
  for (int p = 0; p < snapshot.state.players; ++p) {
    points.push_back(CosmicHex::points(snapshot.state, p));
    badges.push_back(snapshot.state.player[static_cast<std::size_t>(p)].badges);
  }
  game_.scorePops.saw(points, badges, showsNow());
}

// The touch panel's buttons and choosing screens follow the game
// (BottomScreen: the resource picker opens by itself, and so on)
void GameShows::followOnTouchPanel(const TableSnapshot &snapshot) {
  if (!bottomScreen_)
    return;
  // (a choice this brings waits for its show, from this snapshot on:
  // followChoiceWaits)
  bottomScreen_->setChoiceWaits(choiceWaits());
  bottomScreen_->setTurns(snapshot.turns, snapshot.turnsEnded);
  bottomScreen_->setWaitingFor(snapshot.waitingFor);
  bottomScreen_->update(snapshot.state, snapshot.moves, playing_ && snapshot.yourMove,
                        yourRollWaits(snapshot));
  // (a move the touch panel queued, once the rules allow it: a bank
  // trade after ending the turn's offers to players)
  if (playing_ && snapshot.yourMove)
    if (const auto next = bottomScreen_->nextQueued())
      play(*next);
}

// A tip's moment (Tips): in a game you play, shown once (the card told),
// after any showing
void GameShows::noteTip(Tip tip) {
  if (!playing_ || !inGame_ || !tips_.take(tip))
    return;
  if (hooks_.tipsSeen)
    hooks_.tipsSeen(tips_.tips());
  showNextTip();
}

void GameShows::showNextTip() {
  if (!tips_.showNext())
    return;
  if (bottomScreen_)
    bottomScreen_->setTip(tips_.tip());
  touchChanged_ = true;
}

// Your turn after the roll, idle: the hint's wait from when it began (a
// new state, a show or a tip ends it, a touch starts it again)
void GameShows::followIdleHint() {
  if (!bottomScreen_)
    return;
  const bool afterYourRoll =
      game_.latest && game_.latest->yourMove && !yourRollWaits(*game_.latest) &&
      (game_.latest->state.phase == Phase::Main || game_.latest->state.phase == Phase::Trading);
  const bool idle = playing_ && inGame_ && tips_.tips().on() && !tips_.tip() && afterYourRoll &&
                    !showsPlaying() && !banner_.moving(gameNow()) && game_.latest->waitingFor == 0;
  if (bottomScreen_->setIdleHint(tips_.idleHint(idle, now_)))
    touchChanged_ = true;
}

bool GameShows::closeTip() {
  if (!tips_.close())
    return false;
  if (bottomScreen_)
    bottomScreen_->setTip(std::nullopt);
  touchChanged_ = true;
  showNextTip();
  return true;
}

// An offer to you, or a counter to yours, just arrived (the user's: it
// used to just appear): a banner says who offers, in their colour, with the
// deal, waiting its turn as every banner does (showBanner), and the trade
// screen comes down the touch panel once its words have settled
// (TradeArrival)
void GameShows::announceTradeAnswer() {
  if (!bottomScreen_)
    return;
  const TradeRoom &room = bottomScreen_->trade();
  if (game_.tradeArrival.saw(room.answering(), gameNow()))
    showBanner(room.headline(), room.offerWords(), BoardColours::ofPlayer(room.from()),
               AfterWords::Trade);
}

// The start's banner: what's being placed (or, the start move, moved) and
// by whom
void GameShows::startPlacingBanner(const State &state) {
  const bool ship = state.phase == Phase::PlaceShip, moving = state.phase == Phase::StartMove;
  const int turn = state.turn;
  if (you() >= 0 && turn == you())
    showBanner(moving ? "YOUR SHIP'S FIRST MOVE"
               : ship ? "YOUR SHIP"
                      : "YOUR HOME COLONY",
               moving ? "touch a marked corner, then Confirm or A"
               : ship ? "touch an open corner, then Confirm or A"
                      : "touch a corner of a home, then Confirm or A",
               BoardColours::ofPlayer(turn));
  else
    showBanner(names_.upperOf(turn) + (moving ? " MOVES THEIR SHIP"
                                       : ship ? " PLACES A SHIP"
                                              : " CHOOSES A HOME"),
               names_.isPerson(turn) ? "" : "thinking...", BoardColours::ofPlayer(turn));
}

// --------------------------------------------------------------- The dice

// Whether the dice wait for you to throw them: your turn's roll, when
// you're playing (the user's: never thrown for you)
bool GameShows::yourRollWaits(const TableSnapshot &snapshot) const {
  return playing_ && snapshot.waitingForDice && snapshot.viewer >= 0 &&
         snapshot.state.turn == snapshot.viewer && snapshot.diceSeed != thrownSeed_;
}

// Your roll waiting: the banner says ROLL THE DICE, on the turn's band if
// it's still up, and holds until you roll (the user's: with nothing on the
// screen the game looked stuck); then it goes the usual way
void GameShows::promptForYourRoll() {
  const bool waits =
      game_.latest && yourRollWaits() && !rollAsked() && game_.latest->waitingFor == 0;
  // (not before the shows the dice wait for: a find still to show waited
  // in turn for the banner, which holds until you roll, so neither came; nor
  // on the band of the words for someone away, going)
  if (waits && !game_.rollPrompted && shownBeforeRoll() && game_.banners.empty() &&
      gameNow() >= game_.waitingGoneAt) {
    banner_.then(gameNow(), {"ROLL THE DICE", "touch Roll, or press A", true},
                 BoardColours::ofPlayer(you()));
    game_.rollPrompted = true;
  } else if (!waits && game_.rollPrompted) {
    banner_.release(gameNow());
    game_.rollPrompted = false;
  }
}

// The game waiting for someone whose device is away (between devices): the
// banner says for whom (WaitingWords), and holds until they're back or a bot
// plays for them, as ROLL THE DICE holds until you roll. It comes once the
// moves before have shown, a moment after the last, as a banner's gap; a show
// that itself waits for your choice needn't be done, as that's still yours to
// make (the host keeps it: HostTable)
void GameShows::sayWhomItWaitsFor() {
  if (game_.waitingSaid != 0 || !game_.latest)
    return; // (said; or gone as they came back: arrive)
  const double t = showsNow(), g = gameNow();
  const bool toCome = stageTaken() || game_.homePay.current() || game_.discovery.waiting() ||
                      game_.cardPlay.current();
  const bool stillToShow = comingIn() || held(Hold::Start) || banner_.showing(g) ||
                           !game_.banners.empty() || game_.hostRoll || !game_.kept.empty() ||
                           diceOrTheirPayOut() || piecesMoving() || game_.dealt.dealing(t) ||
                           game_.hand.showing(t) || (toCome && !stageWaitsForGame());
  if (game_.latest->waitingFor == 0 || stillToShow) {
    game_.waitingWordsAt = g + kSecondsBetweenBanners;
    return;
  }
  if (g < game_.waitingWordsAt)
    return;
  WaitingWords words =
      waitingWords(game_.latest->waitingFor, game_.latest->botAfterSeconds, names_);
  banner_.start(g, {{std::move(words.title), std::move(words.note), true}}, words.colour);
  game_.waitingSaid = game_.latest->waitingFor;
}

void GameShows::endWaitingWords() {
  const double g = gameNow();
  banner_.release(g);
  game_.waitingSaid = 0;
  game_.waitingGoneAt = g + banner_.remaining(g);
}

// Whether what shows before a roll has been: a home's pay, what a ship
// turned over and a card played, those still to come too, and the stage
// free. Every roll's dice wait for it, on one device and between devices
bool GameShows::shownBeforeRoll() const {
  return !game_.homePay.current() && !game_.discovery.waiting() && !game_.cardPlay.current() &&
         !stageTaken() && !comingIn();
}

// The dice: when the game waits for them, they're thrown into the glass
// container (DiceTray), stepped once a frame until they settle, pulled into
// their badge, the roll's number shown on it, and only then their faces sent
// to the table: nothing on the screens knows them before they've been seen
void GameShows::throwDice() {
  if constexpr (kThisPlatform.network)
    sayWhomItWaitsFor();
  promptForYourRoll();
  if constexpr (kThisPlatform.network)
    if (game_.latest && game_.latest->hostRolls) {
      throwHostsDice();
      return;
    }
  // Yours when you say (Roll, or A); a bot's once its turn's banner has
  // gone (the user's)
  const bool ready = game_.latest &&
                     (yourRollWaits(*game_.latest) ? rollAsked() : !banner_.showing(gameNow())) &&
                     shownBeforeRoll();
  if (roll_.idle() && game_.latest && game_.latest->waitingForDice &&
      game_.latest->diceSeed != thrownSeed_ && ready) {
    game_.rollAsked.reset();
    // (Roll's button goes once they're thrown)
    if (bottomScreen_) {
      bottomScreen_->update(game_.latest->state, game_.latest->moves,
                            playing_ && game_.latest->yourMove, false);
      touchChanged_ = true;
    }
    thrownSeed_ = game_.latest->diceSeed;
    roll_.throwFrom(thrownSeed_, gameNow(), std::nullopt, diceObstacles(Thrown::Roll));
    sound(SoundMoment::DiceThrow, {.show = ShowKind::Dice});
  }
  // (stepped on the game's clock, their hits heard; the faces, once shown,
  // to the table)
  const DiceBefore before = diceBefore();
  const auto faces = roll_.update(gameNow());
  soundDice(before);
  if (faces && hooks_.diceRolled)
    hooks_.diceRolled(faces->first, faces->second);
}

// A game between devices: the host throws the dice. Your Roll (or A) asks
// it to, as a move, once its dice could go out here: your turn's banner and
// home's pay shown, and the roll before it (asked at once, the turn ran on
// under them, and its dice were often never seen). Pressed before then, it's
// kept till then, as on one device. Then anyone's roll, once it comes, is
// thrown here to land on its faces (the shows before it first, as for any
// roll), and what it brought is kept till their number's been shown (arrive)
void GameShows::throwHostsDice() {
  if (!game_.latest)
    return;
  const TableSnapshot &latest = *game_.latest;
  const bool ready = !banner_.showing(gameNow()) && shownBeforeRoll();
  if (roll_.idle() && !game_.hostRoll && ready && game_.banners.empty() && rollAsked() &&
      yourRollWaits()) {
    game_.rollAsked.reset();
    thrownSeed_ = latest.diceSeed;
    // (Roll's button goes once it's asked)
    if (bottomScreen_) {
      bottomScreen_->update(latest.state, latest.moves, playing_ && latest.yourMove, false);
      touchChanged_ = true;
    }
    if (hooks_.play)
      hooks_.play({.kind = Action::Kind::Roll});
  }
  if (roll_.idle() && game_.hostRoll && ready) {
    // (how they fly is this device's own: a seed from where the game is)
    const State &state = game_.kept.front().state;
    const auto seed =
        static_cast<std::uint64_t>(state.round) * 101u +
        static_cast<std::uint64_t>(state.turn) * 7u +
        static_cast<std::uint64_t>(game_.hostRoll->first * 6 + game_.hostRoll->second);
    roll_.throwFrom(seed, gameNow(), game_.hostRoll, diceObstacles(Thrown::Roll));
    game_.hostRoll.reset();
    sound(SoundMoment::DiceThrow, {.show = ShowKind::Dice});
  }
  const DiceBefore before = diceBefore();
  const bool shown = roll_.update(gameNow()).has_value(); // (its faces the host's, played there)
  soundDice(before);
  if (shown)
    takeFirstKept();
}

bool GameShows::rollSeen() const {
  return std::chrono::duration<double>(now_ - rollShownAt_).count() >= kSecondsRollSeen;
}

bool GameShows::goOnFromRoll() {
  if (roll_.stage() != RollDice::Stage::Showing || !inGame_ || gameClock_.paused() || !rollSeen())
    return false;
  if (log_)
    log_->skipped(true);
  roll_.skip(gameNow());
  return true;
}

// The dice's sounds this frame: each hit the physics heard (ImpactKnocks:
// as loud as it was hard, panned to where it was), their warp once they've
// been leaving that long (RollExit::kSoundAt; not if B took them away), and
// the roll's result with its number, as they arrive (or B took them there)
void GameShows::soundDice(DiceBefore before) {
  for (const Knock &knock : roll_.knocks())
    sound(
        SoundMoment::DiceKnock,
        {.loudness = knock.volume, .pan = knock.pan, .pitch = knock.pitch, .show = ShowKind::Dice});
  const RollDice::Stage stage = roll_.stage();
  const float left = before.stage == stage ? before.seconds : 0;
  if (stage == RollDice::Stage::Leaving && left < RollExit::kSoundAt &&
      roll_.stageSeconds() >= RollExit::kSoundAt)
    sound(SoundMoment::DiceWarp, {.show = ShowKind::Dice});
  if (stage == RollDice::Stage::Showing && before.stage != stage) {
    rollShownAt_ = now_;
    sound(SoundMoment::RollResult, {.show = ShowKind::Dice});
  }
}

// ------------------------------------------------------------- Each frame

void GameShows::frame() {
  followInfo();
  // (the trade room open: its tip's moment)
  if (bottomScreen_ && bottomScreen_->mode() == BottomScreen::Mode::Trade)
    noteTip(Tip::Trade);
  updateStart();
  sendYourMove();
  if constexpr (kThisPlatform.network)
    takeKept();
  throwDice();
  // (one show over the board at a time, in the order they came: each
  // waits while another has the stage)
  takeTurn(ShowKind::Discovery);
  updateDiscovery();
  updateSalvage();
  takeTurn(ShowKind::HomePay);
  updateHomePay();
  updateRollPay();
  takeTurn(ShowKind::CardPlay);
  updateCardPlay();
  followChoiceWaits();
  followIdleHint();
  updatePick();
  updateHand();
  // (the cards dealt thrown once the stage is theirs, the dice and their
  // pay gone)
  if (game_.dealt.on() && overBoard() != OverBoard::Dealt)
    game_.dealt.waitFor(showsNow());
  startWaitingBanner();
  updateHolds();
  if (game_.outlineMovedAt && showsNow() - *game_.outlineMovedAt >= kSecondsOutline)
    game_.outlineMovedAt.reset();
  game_.hud.want(hudWanted(), showsNow());
  soundShows();
  log();
  lastFrame_ = now_;
}

// An info view opened or closed (Show resources): the game held while
// it's open, and let go when it closes, if the view was what held it; and
// another player chosen while their panel's open
void GameShows::followInfo() {
  if (!bottomScreen_)
    return;
  if (bottomScreen_->info() != shownInfo_) {
    // (Show resources: its cards in as it opens, back off as it closes)
    if (bottomScreen_->info() == BottomScreen::Info::Resources)
      cards_.open(showsNow());
    else if (shownInfo_ == BottomScreen::Info::Resources)
      cards_.close(showsNow());
    // (another player's panel: down as it opens, up as it closes)
    if (bottomScreen_->info() == BottomScreen::Info::Player) {
      others_.open(bottomScreen_->infoPlayer(), showsNow());
      othersShown_ = bottomScreen_->infoPlayer();
    } else if (shownInfo_ == BottomScreen::Info::Player) {
      others_.close(showsNow());
    }
    shownInfo_ = bottomScreen_->info();
  }
  // (opened as a game under way comes in: held by that alone, as in
  // updateHolds, then by the view, or the others waited till it was closed)
  const bool open = shownInfo_ != BottomScreen::Info::None;
  if (inGame_ && !comingIn() && held(Hold::Info) != open)
    holdFor(Hold::Info, open);
  // (another player chosen while the panel's open: their view; the next
  // player round the table comes in from the right, the one before from
  // the left)
  if (shownInfo_ == BottomScreen::Info::Player && game_.latest) {
    const int which = bottomScreen_->infoPlayer(), players = game_.latest->state.players;
    const int ahead = othersShown_ < 0 ? 1 : (which - othersShown_ + players) % players;
    others_.choose(which, showsNow(), ahead <= players / 2 ? 1 : -1);
    othersShown_ = which;
  }
}

// The start of a game: animations skipped when they're off, the board
// looked at, then who goes first
void GameShows::updateStart() {
  if (animations_ == Animations::Off && skippable())
    skip(false);
  firstRoll_.update(showsNow());
  if (!inGame_)
    return; // (the pause menu: on from here once it closes, never past it)
  if (game_.lookingSince &&
      std::chrono::duration<double>(now_ - *game_.lookingSince).count() >= kSecondsLookingAtBoard)
    startFirstRoll();
  if (firstRoll_.done(showsNow()))
    endFirstRoll();
}

// A roll's pay started once the dice have gone
void GameShows::updateRollPay() {
  // (once the dice have gone from the stage: not over the roll)
  if (game_.rollPay.waiting() && roll_.idle() && !game_.hostRoll && !comingIn())
    game_.rollPay.start(showsNow());
  const bool landed = game_.rollPay.update(showsNow());
  // (the starting hands dealt: now whose placing it is)
  if (landed && game_.placingBannerAfterDeal && game_.latest) {
    game_.placingBannerAfterDeal = false;
    startPlacingBanner(game_.latest->state);
  }
}

// While you choose a resource on the picker, the banner as each choice
// opens (two in a row: one each), then, once it's gone, the card in focus
// shown big on the stage (PickShow; the user's: not behind it)
void GameShows::updatePick() {
  // (a home's star: once the die has landed on it, not while it's still
  // to come out or spinning, as the picker's banner then swept by under it)
  const bool dieLanded = !game_.homePay.choiceStillToShow(showsNow());
  const std::optional<Pickers::ResourceChoice> open =
      bottomScreen_ ? bottomScreen_->resourceChoice() : std::nullopt;
  // (not salvage's: its picks show over its find, SalvageShow; nor one
  // just answered, opened again by a state from before the answer)
  const bool answered = open && game_.answered && game_.answered->sameAs(*open);
  const bool choosing =
      playing_ && game_.latest && game_.latest->yourMove && open && !open->movePerPick &&
      bottomScreen_->mode() == BottomScreen::Mode::Resources && dieLanded && !answered;
  if (!choosing) {
    // (your move made: the choice answered)
    if (game_.bannerFor && game_.latest && !game_.latest->yourMove)
      game_.answered = game_.bannerFor;
    // (the choice made: its banner goes, its question answered, rather than
    // sweeping on under the card it brought)
    if (game_.bannerFor && banner_.moving(gameNow())) {
      banner_.hurry(gameNow());
      bannerHurried();
    }
    game_.banners.dropChoices();
    game_.bannerFor.reset();
    game_.pick.show(std::nullopt, showsNow());
    return;
  }
  const Pickers::ResourceChoice &choice = *open;
  if (!game_.bannerFor || !game_.bannerFor->sameAs(choice)) {
    game_.bannerFor = choice;
    game_.pick.show(std::nullopt, showsNow()); // (the last choice's card gone)
    showBanner("CHOOSE A RESOURCE", std::string(choice.title), Palette::kHighlight,
               AfterWords::Nothing, true);
  }
  game_.pick.show(banner_.moving(gameNow()) ? std::nullopt : bottomScreen_->resourceInFocus(),
                  showsNow());
}

// Your cards gained shown once nothing that brings them is still showing
// (the roll's pay, the home's, choosing one, a discovery) or still to show
// (a find: the next of two starts a frame after the first is done)
void GameShows::updateHand() {
  const double t = showsNow();
  const bool findToCome = game_.discovery.waiting() && !game_.discovery.waitingForChoice(t);
  const bool busy = showsPlaying() || findToCome || game_.rollPay.waiting() || game_.pick.at(t) ||
                    game_.bannerFor || cards_.showing(t) || game_.salvage.on();
  if (game_.hand.waiting() && !game_.hand.showing(t) && !busy)
    game_.hand.start(t);
}

void GameShows::updateCardPlay() { game_.cardPlay.update(showsNow()); }

void GameShows::updateHomePay() { game_.homePay.update(showsNow()); }

// A discovery's close-up drawn before it starts, the map drawn again as
// its tile fades in
void GameShows::updateDiscovery() {
  // (what a ship turned over waits for its close-up to end, the ship landed:
  // not this frame, as one due now starts)
  if (closeUpPlaying())
    game_.discovery.waitFor(showsNow() + 1e-6);
  if (game_.discovery.update(showsNow(), hooks_.closeUpTile))
    touchChanged_ = true;
}

// Salvage over its find's tile (SalvageShow): the show begins once the
// find's words are in (the picker with it: choiceWaits); your picks
// followed as you make them; once its cards have landed, the find's tile
// let go back down
void GameShows::updateSalvage() {
  const double t = showsNow();
  if (!game_.discovery.choiceStillToShow(t))
    game_.salvage.begin(t);
  if (bottomScreen_ && bottomScreen_->mode() == BottomScreen::Mode::Resources &&
      bottomScreen_->resourceChoice() && bottomScreen_->resourceChoice()->movePerPick)
    game_.salvage.choosing(bottomScreen_->resourcesPicked(), t);
  game_.salvage.update(t);
  if (!game_.salvage.on())
    game_.discovery.release(t);
}

// A choice the rules ask of you opens on the touch panel only once its
// show has shown it and the stage is still (choiceWaits): the user's, the
// star's choice came up on the touch panel while the home's die still
// spun to it, and salvage's while its find turned over
void GameShows::followChoiceWaits() {
  if (bottomScreen_ && bottomScreen_->setChoiceWaits(choiceWaits()))
    touchChanged_ = true;
}

bool GameShows::choiceWaits() const {
  const double t = showsNow();
  const bool stillToShow = game_.discovery.choiceStillToShow(t) ||
                           game_.homePay.choiceStillToShow(t) || game_.dealt.dealing(t);
  // (a banner from before: not the choice's own, CHOOSE A RESOURCE)
  const bool bannerBefore = banner_.moving(gameNow()) && !game_.bannerFor;
  return stillToShow || showsPlayingButTheDeal() || bannerBefore;
}

bool GameShows::yourChoiceWaits() const {
  // (an offer to you: answered once its banner has been read and its trade
  // screen is down, as a person answers it; answered at once, its B ended
  // the banner in the frame it came in)
  const double g = gameNow();
  if (playing_ && bottomScreen_ && bottomScreen_->trade().answering() &&
      (game_.tradeArrival.moving(g) || banner_.moving(g)))
    return true;
  // (a choice of resources: once its banner has been read, as a person
  // answers it; answered at once, its banner went in the frame it came in)
  if (playing_ && game_.bannerFor && (banner_.moving(g) || game_.banners.holdsAChoice()))
    return true;
  if (!playing_ || !game_.latest || !game_.latest->yourMove || !choiceWaits())
    return false;
  const State &state = game_.latest->state;
  return Pickers::resourceChoiceOf(state, game_.latest->moves).has_value() ||
         keepChoiceOf(state, game_.latest->moves).has_value();
}

// ------------------------------------------------------------ Holding

void GameShows::holdFor(Hold why, bool on) {
  const auto bit = static_cast<std::uint8_t>(why);
  const std::uint8_t before = game_.holds;
  game_.holds = on ? static_cast<std::uint8_t>(game_.holds | bit)
                   : static_cast<std::uint8_t>(game_.holds & ~bit);
  gameClock_.setPaused(game_.youPaused || held(Hold::Menu) || held(Hold::Info), now_);
  if ((before == 0) != (game_.holds == 0))
    sendHold();
}

void GameShows::togglePaused() {
  game_.youPaused = !game_.youPaused;
  sendHold();
}

// The table held from the moment a move brings something to show until it's
// shown: a discovery (not while it waits for a choice it brings: salvage's,
// made in the game), salvage's cards once taken until they land, a home's
// pay (not while it waits for the game: the star's choice, the next roll),
// the cards flying (from when they're queued, as the dice go), a card
// played; and while the board's pieces move or a banner sweeps (or waits
// for the stage). Without it the table made its next move meanwhile, and
// that move's banner, pieces or show cut short or covered the last's. While
// the show on the stage waits for a move, what's still to come behind it
// doesn't hold the table: the move must be made for the stage to come free
// (held, a bot's choice was never made and the game stalled)
void GameShows::updateHolds() {
  // (a game under way still coming in: held by that alone, so the table hears
  // it's let go the moment these screens are in it, whatever's then to show)
  if (comingIn())
    return;
  const double t = showsNow();
  const bool toComeHolds = !stageWaitsForGame();
  holdFor(Hold::Discovery,
          (toComeHolds && game_.discovery.waiting() && !game_.discovery.waitingForChoice(t)) ||
              game_.salvage.holding());
  holdFor(Hold::HomePay,
          toComeHolds && game_.homePay.current() && !game_.homePay.waitingForGame(t));
  holdFor(Hold::RollPay, game_.rollPay.waiting() || game_.rollPay.moving(t));
  holdFor(Hold::CardPlay, toComeHolds && game_.cardPlay.current() != nullptr);
  // (and while a roll's kept, or what came after it: takeKept)
  holdFor(Hold::Stage, stageStillMoves() || !game_.kept.empty());
}

// The board's pieces moving, or a banner sweeping or waiting for the stage
bool GameShows::stageStillMoves() const {
  return (game_.latest && piecesMoving()) || banner_.moving(gameNow()) ||
         (!stageWaitsForGame() && !game_.banners.empty());
}

// Whether anything here holds the game, but for what's kept (takeKept)
bool GameShows::stillShowing() const {
  constexpr auto kStage = static_cast<std::uint8_t>(Hold::Stage);
  return stageStillMoves() || game_.youPaused || (game_.holds & ~kStage) != 0;
}

// Whether a show over the board has the stage, from its start (a find's,
// from its close-up drawn, the frame before) until it's done, its pauses
// for the game too: a discovery (a find and its salvage's cards are one),
// a home's pay (its die out, waiting for the star's choice or the next roll
// as well), a card played. Counted only while they moved, a show paused for
// a choice gave the stage away: a tile turned over took it from a home's
// die waiting for the star's choice, and a banner started in the pause
// between salvage's cards, each then covered
bool GameShows::onStage(ShowKind kind) const {
  const double t = showsNow();
  switch (kind) {
  case ShowKind::Discovery:
    return game_.discovery.moving(t) || game_.discovery.aboutToStart() || game_.salvage.onStage(t);
  case ShowKind::HomePay:
    return game_.homePay.moving(t) && game_.homePay.out(); // (due, not out yet: it can still wait)
  case ShowKind::CardPlay:
    return game_.cardPlay.moving(t);
  default:
    return false;
  }
}

// Whether the show on the stage waits for a move in the game: a home's die
// for the star's choice or the next roll, a find for salvage's picks
bool GameShows::stageWaitsForGame() const {
  const double t = showsNow();
  return game_.homePay.waitingForGame(t) ||
         (game_.discovery.waitingForChoice(t) && !game_.salvage.holding());
}

// Whether a banner must wait for the stage: a show has it, but for a home's
// die waiting for the game (a banner is drawn over it: the star's choice,
// the turn's)
bool GameShows::stageTaken() const {
  return onStage(ShowKind::Discovery) || onStage(ShowKind::CardPlay) ||
         (onStage(ShowKind::HomePay) && !game_.homePay.waitingForGame(showsNow()));
}

// A banner waits while a show has the stage, and while the dice are out (a
// bot's roll lands on its known faces, so the table can bring the next
// turn before they've settled: that turn's banner swept in over them and
// hid the roll as it came up)
bool GameShows::bannerMustWait() const { return stageTaken() || !roll_.idle() || comingIn(); }

// The cards dealt wait for the dice and their pay too: bought as a roll
// landed (the roll known to the table before its dice settle), they were
// thrown over the rolling dice and the pay's cards flew across them
bool GameShows::diceOrTheirPayOut() const {
  return !roll_.idle() || game_.rollPay.waiting() || game_.rollPay.moving(showsNow());
}

// A show still to start waits while another has the stage or a banner
// sweeps or waits its turn (they took turns before only by luck, each timed as it came: a
// home's die spun unseen under a discovery and then appeared half done)
void GameShows::takeTurn(ShowKind kind) {
  // (a find's close-up drawn: the stage is its already, and a banner come
  // since waits for it)
  if (kind == ShowKind::Discovery && game_.discovery.aboutToStart())
    return;
  static constexpr std::array kOverTheBoard{ShowKind::Discovery, ShowKind::HomePay,
                                            ShowKind::CardPlay};
  const bool another = std::ranges::any_of(
      kOverTheBoard, [&](ShowKind other) { return other != kind && onStage(other); });
  // (a home's pay waits for a find still to come, from the last turn's
  // moves: else its die took the stage first, and its star's choice opened
  // over the find still to show. They come in one state when one person's
  // turn ends and the next person's starts, the console passed between)
  const double now = showsNow();
  const bool findFirst = kind == ShowKind::HomePay && game_.discovery.waiting() &&
                         !game_.discovery.waitingForChoice(now);
  // (the dice too: thrown, they're seen till they've gone)
  // (and banners waiting their turn, before it: they'd have run straight
  // on, ahead of it, before they waited their gap)
  const bool bannerFirst = banner_.moving(gameNow()) || !game_.banners.empty();
  if (!another && !findFirst && !bannerFirst && roll_.idle() && !comingIn())
    return;
  const double soon = now + 1e-6; // (not this frame)
  switch (kind) {
  case ShowKind::Discovery:
    game_.discovery.waitFor(soon);
    break;
  case ShowKind::HomePay:
    game_.homePay.waitFor(soon);
    break;
  case ShowKind::CardPlay:
    game_.cardPlay.waitFor(soon);
    break;
  default:
    break;
  }
}

// A banner: queued behind the one sweeping, on its own band once that one
// has gone and a moment after (kSecondsBetweenBanners: never cutting it
// short, nor running straight on from it, the user's: "YOUR SHIP'S FIRST
// MOVE" ran into "ALTAIR'S TURN"); or, while a show has the stage or the
// dice are out, once they're done (drawn under them, it swept by unseen).
// What comes in `after` its words is timed from them, whenever they come in
void GameShows::showBanner(const std::string &title, const std::string &note,
                           ScratchPadd::Scene::Colour colour, AfterWords after, bool forChoice) {
  const double g = gameNow();
  if (banner_.moving(g) || bannerMustWait() || game_.banners.waits(g)) {
    // (a waiting offer's banner replaced: its screen in place, not waiting
    // for words that won't come)
    for (int offers = game_.banners.dropOffers(); offers > 0; --offers)
      game_.tradeArrival.skip();
    game_.banners.push({title, note, colour, after, forChoice});
    if (after == AfterWords::Trade)
      game_.tradeArrival.waitForBanner();
  } else {
    banner_.start(g, title, note, colour);
    game_.waitingSaid = 0; // (in its place: said again once this has gone)
    afterWords(after);
  }
}

// The next banner waiting, once the stage is free, the banner before has
// gone and a moment has passed: one idea at a time, each given its beat
// (Lasseter, "Principles of Traditional Animation Applied to 3D Computer
// Animation", 2.4 Staging, p. 38)
void GameShows::startWaitingBanner() {
  const double g = gameNow();
  if (banner_.moving(g)) {
    game_.banners.busyUntil(g + banner_.remaining(g));
    return;
  }
  const std::optional<BannerQueue::Waiting> next = game_.banners.next(g, bannerMustWait());
  if (!next)
    return;
  banner_.start(g, {{next->title, next->note}}, next->colour);
  game_.waitingSaid = 0; // (as in showBanner)
  afterWords(next->after);
}

void GameShows::bannerHurried() { game_.banners.hurried(gameNow()); }

void GameShows::afterWords(AfterWords after) {
  const std::optional<double> wordsIn = banner_.lastEntersAt();
  switch (after) {
  case AfterWords::Trade:
    // (after a slide that waits, its words have no time yet: in place at
    // once)
    if (wordsIn)
      game_.tradeArrival.after(*wordsIn - ScratchPadd::Banner::kWordsInAfter);
    else
      game_.tradeArrival.skip();
    break;
  case AfterWords::YourTurn:
    game_.yourTurnAt = wordsIn;
    break;
  case AfterWords::Nothing:
    break;
  }
}

// The table told; and the game's own clock paused only when you've paused
// (A, the pause menu, a view you opened), not while a show holds the table:
// paused by every hold, a banner froze half across and sat under the show
// that held it, and the pieces stopped mid-flight
void GameShows::sendHold() {
  gameClock_.setPaused(game_.youPaused || held(Hold::Menu) || held(Hold::Info), now_);
  if (hooks_.hold)
    hooks_.hold(holding());
}

// ------------------------------------------------------------- Your moves

// (sent once the board's pieces have landed: made while the last move's
// pieces still flew, it cut their flight and landing short)
void GameShows::play(const Action &move) {
  game_.moveWaiting = move;
  sendYourMove();
  if (game_.latest)
    game_.latest->yourMove = false; // (until the game says it's yours again)
}

void GameShows::sendYourMove() {
  if (!game_.moveWaiting || (game_.latest && piecesMoving()))
    return;
  if (hooks_.play)
    hooks_.play(*game_.moveWaiting);
  game_.moveWaiting.reset();
}

void GameShows::takeConsole() {
  if (!passing() || game_.taking)
    return;
  game_.taking = true; // (the curtain stays till the game comes as they see it)
  if (hooks_.takeConsole)
    hooks_.takeConsole();
}

void GameShows::followHolder(const TableSnapshot &snapshot) {
  game_.taking = false;
  if (snapshot.viewer == you_)
    return;
  you_ = snapshot.viewer;
  names_.setPerson(you_);
  touchChanged_ = true;
  if (!bottomScreen_)
    return;
  bottomScreen_->lookAway();
  bottomScreen_->setNames(names_);
}

bool GameShows::use(const BottomScreen::Outcome &outcome) {
  if (outcome.roll && yourRollWaits())
    askRoll();
  if (!outcome.play || !game_.latest || !game_.latest->yourMove)
    return false;
  play(*outcome.play);
  return true;
}

// ------------------------------------------------------------ Skipping

// Whether something is animating that B (Back) can skip to its end: the
// dice, who goes first, the board's pieces moving, the turn's banner, the
// trade screen coming in, a tile turned over, salvage's cards, a home's or a
// roll's pay, the cards dealt coming in
bool GameShows::skippable() const {
  if (!inGame_ || !game_.latest)
    return false;
  if (!roll_.idle() || firstRoll_.on() || game_.lookingSince || game_.celebration)
    return true;
  if (piecesMoving())
    return true;
  if (banner_.moving(gameNow()) || // (not a prompt waiting for you)
      game_.tradeArrival.moving(gameNow()))
    return true;
  const double t = showsNow();
  return game_.dealt.dealing(t) || game_.discovery.moving(t) || game_.discovery.aboutToStart() ||
         game_.salvage.moving(t) || game_.homePay.moving(t) || game_.rollPay.moving(t) ||
         game_.cardPlay.moving(t);
}

// Every animation straight to its end frame (the user's: B, or every
// frame when Animations is Off)
void GameShows::skip(bool pressed) {
  if (log_)
    log_->skipped(pressed);
  // (the cards dealt waiting for the stage are still to come: thrown
  // afresh after, not part way)
  const bool dealtWaits = game_.dealt.on() && overBoard() != OverBoard::Dealt;
  // (a find whose close-up was just drawn has the stage: playing already)
  game_.discovery.startIfAboutTo(showsNow());
  // The shows: their clock on past any of their ends. Those not yet seen
  // moving in a frame (a home's pay after the banner, a discovery after the
  // ship's flight, the next card played; one due this very moment too, B
  // pressed before its first frame) start afresh after it: B ends what's
  // animating, not what's to come (jumped past too, a home's pay skipped by
  // B on the banner before it showed its die at its end, or not at all)
  static constexpr double kPastAnyShow = 30;
  showClock_.skipAhead(kPastAnyShow);
  game_.discovery.waitFor(showsNow());
  game_.homePay.waitFor(showsNow());
  game_.cardPlay.waitFor(showsNow());
  // Who goes first: each die set down and the order read
  if (game_.lookingSince)
    startFirstRoll();
  for (int i = 0; i < 16 && firstRoll_.on() && !firstRoll_.done(showsNow()); ++i)
    firstRoll_.hurry(showsNow());
  if (firstRoll_.done(showsNow()))
    endFirstRoll();
  // The board's pieces where they were going, the camera easing back, the
  // turn's banner gone
  game_.motionStarted = std::min(game_.motionStarted, gameNow() - 2 * closeUp_.boardMoving());
  camera_.release();
  banner_.hurry(gameNow());  // (a prompt waiting for you stays)
  bannerHurried();           // (those waiting still to come, each after its gap)
  game_.tradeArrival.skip(); // (the trade screen in place)
  // (the roll's number at once; and on from it, but not from one that's only
  // just come, B pressed for the dice before it)
  const DiceBefore before = diceBefore();
  if (!pressed || before.stage != RollDice::Stage::Showing || rollSeen())
    roll_.skip(gameNow());
  // (only the ending's sound of what was cut short: the roll's)
  soundDice(before);
  if (dealtWaits)
    game_.dealt.waitFor(showsNow());
  showSounds_.skipped();
}

void GameShows::tradeScreenInPlace() {
  game_.tradeArrival.skip();
  touchChanged_ = true;
}

bool GameShows::closeUpPlaying() const {
  return game_.latest && closeUp_.watched && piecesMoving();
}

bool GameShows::endCloseUp() {
  camera_.release(); // (the camera back now, unless you've picked a ship)
  if (!closeUpPlaying())
    return false;
  if (log_)
    log_->skipped(true);
  game_.motionStarted = gameNow() - 2 * closeUp_.boardMoving();
  showSounds_.pieces.skipped();
  updateHolds();
  return true;
}

// --------------------------------------------------------- The win

void GameShows::celebrate(const State &state) {
  std::vector<ScratchPadd::Scene::Vector3> ships, colonies;
  for (const Ship &ship : state.ships)
    if (ship.owner == state.winner)
      ships.push_back(BoardPieces::at(ship.corner));
  for (const Station &station : state.stations)
    if (station.owner == state.winner && station.colony)
      colonies.push_back(BoardPieces::at(station.at));
  game_.celebration.emplace(ships, colonies, showsNow());
  sound(SoundMoment::Fanfare, {.show = ShowKind::Celebration});
}

bool GameShows::celebrationOver() const {
  return game_.celebration && game_.celebration->over(showsNow());
}

// ------------------------------------------------------- What shows

GameShows::OverBoard GameShows::overBoard() const {
  const double t = showsNow();
  if (firstRoll_.on() && game_.latest)
    return OverBoard::FirstRoll;
  if (others_.showing(t) && game_.latest && others_.which() >= 0)
    return OverBoard::OtherPlayers;
  if (game_.discovery.moving(t))
    return OverBoard::Discovery;
  if (game_.salvage.moving(t) && game_.latest)
    return OverBoard::Salvage;
  if (game_.pick.at(t) && game_.latest && bottomScreen_ && bottomScreen_->resourceChoice())
    return OverBoard::Pick;
  if (game_.homePay.moving(t) && game_.latest)
    return OverBoard::HomePay;
  if (game_.cardPlay.moving(t) && game_.latest)
    return OverBoard::CardPlay;
  if (game_.dealt.on() && !diceOrTheirPayOut())
    return OverBoard::Dealt;
  return OverBoard::Hud;
}

bool GameShows::showsPlaying() const { return showsPlayingButTheDeal() || game_.dealt.on(); }

// (the cards dealt wait for your choice: on till it's made)
bool GameShows::showsPlayingButTheDeal() const {
  const double t = showsNow();
  // (one due while another has the stage is still to come, put back each
  // frame: takeTurn. Taken for playing between frames, a home's pay queued
  // behind a find that waits for its salvage kept a player who waits for
  // the shows, the scripted one, from ever choosing)
  const bool homePay =
      game_.homePay.moving(t) && !game_.homePay.waitingForGame(t) && !onStage(ShowKind::Discovery);
  // (...nor a card played behind either: one behind your star did the same)
  const bool cardPlay =
      game_.cardPlay.moving(t) && !onStage(ShowKind::Discovery) && !onStage(ShowKind::HomePay);
  // (a find waiting for its choice: the game goes on, for it to be made)
  const bool discovery = (game_.discovery.moving(t) && !game_.discovery.waitingForChoice(t)) ||
                         game_.discovery.aboutToStart();
  return !roll_.idle() || piecesMoving() || discovery || game_.salvage.moving(t) || homePay ||
         game_.rollPay.moving(t) || cardPlay || firstRoll_.on();
}

bool GameShows::moving() const {
  const double t = showsNow();
  return showsPlaying() || banner_.moving(gameNow()) || cards_.moving(t) || others_.moving(t) ||
         game_.outlineMovedAt || game_.scorePops.popping(t) || game_.celebration ||
         game_.pick.moving(t) || game_.hand.moving(t) || game_.hud.moving(t) ||
         (turnLine() && turnLine()->shown < 1) || camera_.rig().away();
}

// A turn just ended (the table's count of them up since the last
// snapshot): told in a line for a while, if it was a bot's. Not the
// game's last: the win says what came of it
void GameShows::noteTurnEnded(const TableSnapshot &snapshot) {
  // (not one from before these screens came: a game under way)
  const bool ended =
      game_.latest && snapshot.turnsEnded > game_.turnsSeen && !snapshot.turns.empty();
  game_.turnsSeen = snapshot.turnsEnded;
  if (!ended || Game::isOver(snapshot.state))
    return;
  const TurnLog::Turn &turn = snapshot.turns.back();
  if (you() >= 0 && turn.player == you())
    return;
  game_.turnLine = turn;
  turnLineAt_ = gameNow();
}

std::optional<GameShows::TurnLine> GameShows::turnLine() const {
  if (!game_.turnLine)
    return std::nullopt;
  const double age = gameNow() - turnLineAt_;
  if (age < 0 || age >= kSecondsTurnLine)
    return std::nullopt;
  const double in = std::min(age, kSecondsTurnLine - age) / kSecondsTurnLineFade;
  return TurnLine{&*game_.turnLine, static_cast<float>(std::min(1.0, in))};
}

// Whether the HUD shows: over the board unless a show has taken the stage
// from it; back as a tile or a home's die starts back to its place (the
// user's review: it came back a second after the tile had landed)
bool GameShows::hudWanted() const {
  const double t = showsNow();
  switch (overBoard()) {
  case OverBoard::Hud:
    return true;
  case OverBoard::Discovery:
    return game_.discovery.goingBack(t);
  case OverBoard::HomePay:
    return game_.homePay.goingBack(t);
  default:
    return false;
  }
}

std::optional<float> GameShows::outlineRow() const {
  if (!game_.outlineMovedAt || !game_.latest)
    return std::nullopt;
  const float moved = ScratchPadd::Motion::along(
      ScratchPadd::Motion::Curve::EaseInOut,
      static_cast<float>(showsNow() - *game_.outlineMovedAt) / kSecondsOutline);
  if (moved >= 1)
    return std::nullopt;
  const auto from = static_cast<float>(outlineFrom_);
  return from + (static_cast<float>(game_.latest->state.turn) - from) * moved;
}

bool GameShows::takeTouchChanged() { return std::exchange(touchChanged_, false); }

// --------------------------------------------------------- The sounds

void GameShows::answerTouch(bool refused) {
  sound(refused ? SoundMoment::No : SoundMoment::Tap);
  tips_.touched(now_); // (not idle: the hint's wait starts again)
}

// (Animations Off: only the results, and touches, sound; a bot's turn's
// shows as a bot's)
void GameShows::sound(SoundMoment moment, SoundAsked asked) {
  if (!sounds_ || (animations_ == Animations::Off && cueOf(moment).role == SoundRole::Show))
    return;
  asked.bot = cueOf(moment).role != SoundRole::Touch && botsTurn_;
  sounds_->play(moment, std::chrono::duration<double>(now_.time_since_epoch()).count(), asked);
}

// The shows' marks passed on their clock this frame: the cards flicked off
// as they fly and landing (one stolen from you, a low "no"), an action card
// turned over, the cards dealt turned over, a tile turned over, a home's
// die spinning and back in its place; and on the game's clock a banner
// sweeping in (yours, your turn's figure as its words come), the board's
// pieces flying and a building landing; points and badges as they pop in
void GameShows::soundShows() {
  if (!sounds_)
    return;
  const double t = showsNow();
  const double now = std::chrono::duration<double>(now_.time_since_epoch()).count();
  const bool off = animations_ == Animations::Off; // (no show's sounds, only results)
  // (a timeline's marks are made only while it has a show: with none it
  // only forgets the last)
  const auto follow = [&](SoundTimeline &timeline, std::optional<double> key, double clock,
                          const auto &addMarks) {
    showSounds_.follow(timeline, key, clock, !off, *sounds_, now, botsTurn_, addMarks);
  };
  follow(showSounds_.flights,
         game_.rollPay.waiting() ? std::nullopt : std::optional(game_.rollPay.startAt()), t,
         [&](std::vector<SoundMark> &marks) { game_.rollPay.soundMarks(marks, you()); });
  follow(showSounds_.cardPlay, game_.cardPlay.startedAt(), t,
         [&](std::vector<SoundMark> &marks) { game_.cardPlay.soundMarks(marks); });
  follow(showSounds_.dealt, game_.dealt.on() ? std::optional(game_.dealt.thrownAt()) : std::nullopt,
         t, [&](std::vector<SoundMark> &marks) { game_.dealt.soundMarks(marks); });
  follow(showSounds_.discovery,
         game_.discovery.moving(t) ? game_.discovery.startsAt() : std::nullopt, t,
         [&](std::vector<SoundMark> &marks) { game_.discovery.soundMarks(marks); });
  follow(showSounds_.homePay,
         game_.homePay.moving(t) ? std::optional(game_.homePay.outAt()) : std::nullopt, t,
         [&](std::vector<SoundMark> &marks) { game_.homePay.soundMarks(marks); });
  // (a point's or a badge's: whose it is says how loud, not whose turn)
  showSounds_.follow(
      showSounds_.score, game_.scorePops.soundKey(t), t, !off, *sounds_, now, false,
      [&](std::vector<SoundMark> &marks) { game_.scorePops.soundMarks(marks, you()); });
  // (a banner as it shows: one replaced before it showed is never heard)
  const double g = gameNow();
  const std::optional<double> banner =
      banner_.showing(g) ? banner_.startedAt() : std::optional<double>();
  follow(showSounds_.banner, banner, g, [&](std::vector<SoundMark> &sweep) {
    addMark(sweep, {.at = *banner, .moment = SoundMoment::Banner});
    // (your turn's: its figure as the words ease in)
    if (game_.yourTurnAt && *game_.yourTurnAt >= *banner)
      for (std::size_t i = 0; i < kYourTurnSteps.size(); ++i)
        addMark(sweep, {.at = *game_.yourTurnAt + ScratchPadd::Banner::kWordsIn / 2 +
                              kYourTurnBeat * static_cast<double>(i),
                        .moment = SoundMoment::YourTurn,
                        .pitch = pitchOfSteps(kYourTurnSteps[i])});
  });
  // (heard only while its pieces move: B, or the next move's pieces in
  // their place, takes what's still to come with them)
  follow(showSounds_.pieces, piecesMoving() ? std::optional(game_.motionStarted) : std::nullopt, g,
         [&](std::vector<SoundMark> &pieces) {
           // (on its flight's time: after a close-up's way in, as long as it flies)
           const double takeOff = game_.motionStarted + closeUp_.lead;
           if (game_.motion.shipsFly())
             addMark(pieces, {.at = takeOff, .moment = SoundMoment::Flight});
           if (game_.motion.blockadeFlies())
             addMark(pieces,
                     {.at = takeOff, .moment = SoundMoment::Flight, .pitch = kBlockadePitch});
           if (game_.motion.builds())
             addMark(pieces, {.at = takeOff + BoardMotion::kLanded * closeUp_.flight,
                              .moment = SoundMoment::Build});
         });
}

} // namespace CosmicHex::Handheld
