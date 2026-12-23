#include <CosmicHex/Handheld/GameShows.hpp>

#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/CardChoices.hpp>
#include <CosmicHex/Handheld/Palette.hpp>
#include <CosmicHex/Handheld/PlatformProfile.hpp>
#include <ScratchPadd/Motion/Motion.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <string>
#include <utility>

namespace CosmicHex::Handheld {

GameShows::GameShows(float stageWidth, RealClock::time_point start)
    : now_(start), lastFrame_(start), gameClock_(start), showClock_(start), cameraStepped_(start),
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
  const bool starting = comingDown_ || lookingSince_.has_value() || firstRoll_.on();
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
  comingDown_ = comingDown;
  pace(0);
  holds_ = comingDown ? static_cast<std::uint8_t>(Hold::Start) : 0;
  if (sounds_)
    sounds_->playMusic(Tune::Game);
}

// (every show and hold of the last game gone: a new game starts clean)
void GameShows::stopGame() {
  latest_.reset();
  motion_ = BoardMotion();
  motionStarted_ = -1e9;
  camera_.rest();
  picked_.reset();
  heldUntil_ = -1;
  yourTurnAt_.reset();
  roll_.stop();
  rollAsked_ = rollPrompted_ = false;
  hostRoll_.reset();
  comingDown_ = false;
  lookingSince_.reset();
  banner_.stop();
  bannersWaiting_.clear();
  bannerFreeAt_ = -1e9;
  bannerFor_.reset();
  answered_.reset();
  tradeArrival_ = TradeArrival();
  moveWaiting_.reset();
  placingBannerAfterDeal_ = false;
  outlineMovedAt_.reset();
  hud_ = Fading(kSecondsHudFade);
  discovery_ = DiscoveryShow();
  dealt_ = DealtShow();
  firstRoll_.stop();
  homePay_ = HomePayShow();
  rollPay_ = RollPayShow();
  scorePops_ = ScorePops();
  cardPlay_ = CardPlayShow();
  salvage_ = SalvageShow();
  pick_ = PickShow();
  hand_ = HandShow();
  celebration_.reset();
  turnLine_.reset();
  turnsSeen_ = 0;
  tip_.reset();
  tipsWaiting_.clear();
  if (bottomScreen_)
    bottomScreen_->setTip(std::nullopt);
  holds_ = 0;
  youPaused_ = false;
  taking_ = false;
}

void GameShows::boardDown() {
  comingDown_ = false;
  lookingSince_ = now_;
}

// After the board comes down: who goes first, fading in over it (the
// user's: a moment to look at the board first); each player's die, those
// tied rolling again, until A or it's done; then the game goes on
void GameShows::startFirstRoll() {
  lookingSince_.reset();
  if (inGame_ && latest_)
    firstRoll_.start(latest_->firstRoll,
                     static_cast<std::uint64_t>(now_.time_since_epoch().count()),
                     kThisPlatform.diceStep, showsNow(), diceObstacles(Thrown::WhoGoesFirst));
}

void GameShows::hurryFirstRoll() {
  firstRoll_.hurry(showsNow());
  if (firstRoll_.done(showsNow()))
    endFirstRoll();
}

void GameShows::endFirstRoll() {
  firstRoll_.stop();
  pace(pacedTurn_); // (the start over: the turn's own pace)
  if (inGame_)
    holdFor(Hold::Start, false);
  // (with starting hands to deal, the placing's banner waits for the deal)
  if (latest_ && latest_->state.phase != Phase::StartCardsDraw)
    startPlacingBanner(latest_->state);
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
} // namespace

void GameShows::arrive(const TableSnapshot &snapshot) {
  idleSince_.reset(); // (a new state: the hint's wait starts again)
  // (moves made: a choice answered is behind the game now)
  if (!snapshot.played.empty())
    answered_.reset();
  if (log_)
    log_->setContext(movesOf(snapshot));
  followHolder(snapshot);
  // (whose turn it is now: the shows it brings at their pace)
  if (snapshot.state.turn != pacedTurn_)
    pace(snapshot.state.turn);
  // (the host's roll, its dice thrown here to land on it: throwHostsDice)
  if (kThisPlatform.network && snapshot.hostRolls)
    for (const TableGame::Played &move : snapshot.played)
      if (move.action.kind == Action::Kind::Roll)
        hostRoll_ = std::pair{move.action.a, move.action.b};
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
    motionStarted_ = gameNow();
  showGains(snapshot);
  noteTurnEnded(snapshot);
  latest_ = snapshot;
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
  if (!latest_)
    return false;
  bool moved = false;
  if (BoardMotion next(latest_->state, snapshot.state, &motion_); next.anything()) {
    if (log_ && piecesMoving())
      log_->replaced(ShowKind::Pieces);
    closeUp_ = closeUpFor(snapshot, next);
    motion_ = std::move(next);
    moved = true;
  }
  // Tiles turned over: each shown big on the stage, one after
  // another, once the ship's slide is done (DiscoveryShow)
  // (a person's finds in full, as a home's pay; a bot's lighter)
  const int mover = latest_->state.turn;
  discovery_.arrived(latest_->state, snapshot.state, showsNow() + kSecondsAnimating,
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
  for (const TableGame::Played &move : snapshot.played) {
    if (move.action.kind != Action::Kind::Move)
      continue;
    const bool yours = playing_ && move.player == you_;
    if (!yours && closeUps_ == CloseUps::Yours)
      return ShipCloseUp::none();
    // (a bot's turn on Quick: no lead-in, so watching adds no waiting; the
    // camera catches the ship up as it flies)
    const bool leadIn = !(botsTurn_ && bots_ == Bots::Quick);
    return ShipCloseUp::closeUp(camera_.secondsToFrame(motion.shipAt(*ship, 0), kCloseUpTilt),
                                leadIn);
  }
  return ShipCloseUp::none();
}

void GameShows::pickShip(std::optional<ScratchPadd::Scene::Vector3> at) {
  const bool yoursWatched = playing_ && closeUps_ != CloseUps::Off;
  picked_ = yoursWatched ? at : std::nullopt;
}

// Where the show camera is aimed now: the ship flying, if it's watched
// close, low over the board, and there for kSecondsHeldClose after it
// lands; else the ship you've picked, not as low (low is for watching a
// move, not for choosing one); else nothing, the game's own camera
std::optional<CameraRig::Close> GameShows::cameraAim() {
  const auto ship = motion_.flyingShip();
  if (latest_ && closeUp_.watched && ship && piecesMoving()) {
    const double elapsed = gameNow() - motionStarted_;
    heldAt_ = motion_.shipAt(*ship, std::min(1.0f, closeUp_.flightAt(elapsed)));
    heldAt_.y = 0; // (the board's plane under it)
    if (closeUp_.sinceLanded(elapsed) < 0)
      heldUntil_ = cameraClock_ + kSecondsHeldClose; // (counted from its landing)
    return CameraRig::Close{.at = heldAt_, .tilt = kCloseUpTilt};
  }
  if (picked_)
    return CameraRig::Close{.at = *picked_, .tilt = 0};
  if (cameraClock_ < heldUntil_)
    return CameraRig::Close{.at = heldAt_, .tilt = kCloseUpTilt};
  return std::nullopt;
}

ScratchPadd::Scene::Camera GameShows::boardCamera(const ScratchPadd::Scene::Camera &game) {
  const double seconds = std::min(std::chrono::duration<double>(now_ - cameraStepped_).count(),
                                  CameraRig::kLongestStep) *
                         rateOf(animations_);
  cameraStepped_ = now_;
  if (animations_ == Animations::Off) {
    camera_.rest(); // (no shows: the camera stays the game's)
    return game;
  }
  cameraClock_ += seconds;
  camera_.aim(cameraAim());
  camera_.step(seconds, game);
  return camera_.over(game);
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
  const Phase phase = snapshot.state.phase;
  const bool placing =
      phase == Phase::PlaceColony || phase == Phase::PlaceShip || phase == Phase::StartMove;
  const bool newPlacer =
      !latest_ || snapshot.state.turn != latest_->state.turn || phase != latest_->state.phase;
  if (placing && newPlacer && dealsStartingHands(snapshot))
    placingBannerAfterDeal_ = true; // (updateRollPay starts it as the deal ends)
  else if (placing && newPlacer && !firstRoll_.on() && !comingDown_ && !lookingSince_)
    startPlacingBanner(snapshot.state);
  if (latest_ && snapshot.state.finalRound && !latest_->state.finalRound)
    announceFinalRound(snapshot.state);
  if (latest_ && snapshot.state.turn != latest_->state.turn && !placing &&
      snapshot.state.winner < 0)
    startTurnBanner(snapshot.state);
}

// A new turn: whose (in the final round, their last; yours: the roll's
// prompt follows on the same band when the roll waits for you:
// promptForYourRoll)
void GameShows::startTurnBanner(const State &state) {
  const int turn = state.turn;
  const bool yours = you() >= 0 && turn == you();
  const std::string turnWords = state.finalRound ? "LAST TURN" : "TURN";
  // (another person's: the console passed to them, not thought over)
  showBanner(yours ? "YOUR " + turnWords : names_.upperOf(turn) + "'S " + turnWords,
             yours || names_.isPerson(turn) ? "" : "thinking...", BoardColours::ofPlayer(turn),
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
  homePay_.saw(snapshot.played, snapshot.state, names_.isPerson(turn) ? turn : you(),
               showsNow() + banner_.remaining(gameNow()));
  // A roll's pay: once the dice are pulled away (RollPayShow)
  if (latest_)
    rollPay_.saw(snapshot.played, latest_->state, showsNow());
  // An action card played, or a Charter revealed: shown big (CardPlayShow)
  cardPlay_.saw(snapshot.played, showsNow());
  // Salvage: its picks over its find's tile (SalvageShow)
  salvage_.saw(snapshot.played, snapshot.state, you(), showsNow());
  // Your two cards dealt after buying: thrown onto the stage
  const bool keeping = playing_ && snapshot.yourMove && snapshot.state.phase == Phase::KeepContract;
  const auto choice = keeping ? keepChoiceOf(snapshot.state, snapshot.moves) : std::nullopt;
  if (choice)
    dealt_.deal(choice->cards, showsNow());
  else
    dealt_.stop();
  // A new turn: the points bars' outline moves to its row
  if (latest_ && snapshot.state.turn != latest_->state.turn) {
    outlineFrom_ = latest_->state.turn;
    outlineMovedAt_ = showsNow();
  }
}

// Your cards gained (your hand shown, the new ones dropping in: HandShow),
// and points and badges won (popping in: ScorePops)
void GameShows::showGains(const TableSnapshot &snapshot) {
  // (yours: not across the console being passed, from one person's to another's)
  if (latest_ && you() >= 0 && latest_->viewer == snapshot.viewer) {
    const auto yours = static_cast<std::size_t>(you());
    Resources added{};
    bool any = false;
    for (std::size_t r = 0; r < added.size(); ++r) {
      added[r] = std::max(0, snapshot.state.player[yours].resources[r] -
                                 latest_->state.player[yours].resources[r]);
      any = any || added[r] > 0;
    }
    if (any)
      hand_.gained(added);
  }
  std::vector<int> points, badges;
  for (int p = 0; p < snapshot.state.players; ++p) {
    points.push_back(CosmicHex::points(snapshot.state, p));
    badges.push_back(snapshot.state.player[static_cast<std::size_t>(p)].badges);
  }
  scorePops_.saw(points, badges, showsNow());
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
    hooks_.tipsSeen(tips_);
  tipsWaiting_.push_back(tip);
  showNextTip();
}

void GameShows::showNextTip() {
  if (tip_ || tipsWaiting_.empty())
    return;
  tip_ = tipsWaiting_.front();
  tipsWaiting_.erase(tipsWaiting_.begin());
  if (bottomScreen_)
    bottomScreen_->setTip(tip_);
  touchChanged_ = true;
}

// Your turn after the roll, idle: the hint's wait from when it began (a
// new state, a show or a tip ends it, a touch starts it again)
void GameShows::followIdleHint() {
  if (!bottomScreen_)
    return;
  const bool afterYourRoll =
      latest_ && latest_->yourMove && !yourRollWaits(*latest_) &&
      (latest_->state.phase == Phase::Main || latest_->state.phase == Phase::Trading);
  const bool idle = playing_ && inGame_ && tips_.on() && !tip_ && afterYourRoll &&
                    !showsPlaying() && !banner_.moving(gameNow());
  if (!idle)
    idleSince_.reset();
  else if (!idleSince_)
    idleSince_ = now_;
  const bool hint =
      idleSince_ && std::chrono::duration<double>(now_ - *idleSince_).count() >= kIdleHintSeconds;
  if (bottomScreen_->setIdleHint(hint))
    touchChanged_ = true;
}

bool GameShows::closeTip() {
  if (!tip_)
    return false;
  tip_.reset();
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
  if (tradeArrival_.saw(room.answering(), gameNow()))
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
  const bool waits = latest_ && yourRollWaits(*latest_) && !rollAsked_;
  // (not before the shows the dice wait for: a find still to show waited
  // in turn for the banner, which holds until you roll, so neither came)
  const bool showsFirst = homePay_.current() || discovery_.waiting() || cardPlay_.current();
  if (waits && !rollPrompted_ && !showsFirst && bannersWaiting_.empty() && !stageTaken()) {
    banner_.then(gameNow(), {"ROLL THE DICE", "touch Roll, or press A", true},
                 BoardColours::ofPlayer(you()));
    rollPrompted_ = true;
  } else if (!waits && rollPrompted_) {
    banner_.release(gameNow());
    rollPrompted_ = false;
  }
}

// The dice: when the game waits for them, they're thrown into the glass
// container (DiceTray), stepped once a frame until they settle, shown for
// a moment, their faces sent to the table, and the container pulled off
// the stage
void GameShows::throwDice() {
  promptForYourRoll();
  if constexpr (kThisPlatform.network)
    if (latest_ && latest_->hostRolls) {
      throwHostsDice();
      return;
    }
  // Yours when you say (Roll, or A); a bot's once its turn's banner has
  // gone (the user's)
  const bool ready = latest_ &&
                     (yourRollWaits(*latest_) ? rollAsked_ : !banner_.showing(gameNow())) &&
                     !homePay_.current() && !discovery_.waiting() && !cardPlay_.current() &&
                     !stageTaken(); // (and the shows before them first, even those still to come)
  if (roll_.idle() && latest_ && latest_->waitingForDice && latest_->diceSeed != thrownSeed_ &&
      ready) {
    rollAsked_ = false;
    // (Roll's button goes once they're thrown)
    if (bottomScreen_) {
      bottomScreen_->update(latest_->state, latest_->moves, playing_ && latest_->yourMove, false);
      touchChanged_ = true;
    }
    thrownSeed_ = latest_->diceSeed;
    roll_.throwFrom(thrownSeed_, gameNow(), std::nullopt, diceObstacles(Thrown::Roll));
    sound(SoundMoment::DiceThrow, {.show = ShowKind::Dice});
  }
  // (stepped on the game's clock, their hits heard; the faces, once shown,
  // to the table)
  const bool wasRolling = roll_.stage() == RollDice::Stage::Rolling;
  const auto faces = roll_.update(gameNow());
  soundDice(wasRolling);
  if (faces && hooks_.diceRolled)
    hooks_.diceRolled(faces->first, faces->second);
}

// A game between devices: the host throws the dice. Your Roll (or A) asks
// it to, as a move; then anyone's roll, once it comes, is thrown here to
// land on its faces (the shows before it first, as for any roll), and its
// pay waits for the dice to go (updateRollPay)
void GameShows::throwHostsDice() {
  if (!latest_)
    return;
  const TableSnapshot &latest = *latest_;
  if (rollAsked_ && yourRollWaits(latest)) {
    rollAsked_ = false;
    thrownSeed_ = latest.diceSeed;
    // (Roll's button goes once it's asked)
    if (bottomScreen_) {
      bottomScreen_->update(latest.state, latest.moves, playing_ && latest.yourMove, false);
      touchChanged_ = true;
    }
    if (hooks_.play)
      hooks_.play({.kind = Action::Kind::Roll});
  }
  const bool ready = !banner_.showing(gameNow()) && !homePay_.current() && !discovery_.waiting() &&
                     !cardPlay_.current() && !stageTaken();
  if (roll_.idle() && hostRoll_ && ready) {
    // (how they fly is this device's own: a seed from where the game is)
    const auto seed = static_cast<std::uint64_t>(latest.state.round) * 101u +
                      static_cast<std::uint64_t>(latest.state.turn) * 7u +
                      static_cast<std::uint64_t>(hostRoll_->first * 6 + hostRoll_->second);
    roll_.throwFrom(seed, gameNow(), hostRoll_, diceObstacles(Thrown::Roll));
    hostRoll_.reset();
    sound(SoundMoment::DiceThrow, {.show = ShowKind::Dice});
  }
  const bool wasRolling = roll_.stage() == RollDice::Stage::Rolling;
  roll_.update(gameNow()); // (its faces the host's, already played)
  soundDice(wasRolling);
}

// The dice's sounds this frame: each hit the physics heard (ImpactKnocks:
// as loud as it was hard, panned to where it was), and the roll once they
// settle (or B took them there)
void GameShows::soundDice(bool wasRolling) {
  for (const Knock &knock : roll_.knocks())
    sound(
        SoundMoment::DiceKnock,
        {.loudness = knock.volume, .pan = knock.pan, .pitch = knock.pitch, .show = ShowKind::Dice});
  if (wasRolling && roll_.stage() == RollDice::Stage::Showing)
    sound(SoundMoment::RollResult, {.show = ShowKind::Dice});
}

// ------------------------------------------------------------- Each frame

void GameShows::frame() {
  followInfo();
  // (the trade room open: its tip's moment)
  if (bottomScreen_ && bottomScreen_->mode() == BottomScreen::Mode::Trade)
    noteTip(Tip::Trade);
  updateStart();
  sendYourMove();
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
  if (dealt_.on() && overBoard() != OverBoard::Dealt)
    dealt_.waitFor(showsNow());
  startWaitingBanner();
  updateHolds();
  if (outlineMovedAt_ && showsNow() - *outlineMovedAt_ >= kSecondsOutline)
    outlineMovedAt_.reset();
  hud_.want(hudWanted(), showsNow());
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
    if (inGame_)
      holdFor(Hold::Info, shownInfo_ != BottomScreen::Info::None);
  }
  // (another player chosen while the panel's open: their view; the next
  // player round the table comes in from the right, the one before from
  // the left)
  if (shownInfo_ == BottomScreen::Info::Player && latest_) {
    const int which = bottomScreen_->infoPlayer(), players = latest_->state.players;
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
  if (lookingSince_ &&
      std::chrono::duration<double>(now_ - *lookingSince_).count() >= kSecondsLookingAtBoard)
    startFirstRoll();
  firstRoll_.update(showsNow());
  if (firstRoll_.done(showsNow()))
    endFirstRoll();
}

// A roll's pay started once the dice have gone
void GameShows::updateRollPay() {
  // (once the dice have gone from the stage: not over the roll)
  if (rollPay_.waiting() && roll_.idle() && !hostRoll_)
    rollPay_.start(showsNow());
  const RollPayShow::Step step = rollPay_.update(showsNow());
  // (the starting hands dealt: now whose placing it is)
  if (step.letGo && placingBannerAfterDeal_ && latest_) {
    placingBannerAfterDeal_ = false;
    startPlacingBanner(latest_->state);
  }
}

// While you choose a resource on the picker, the banner as each choice
// opens (two in a row: one each), then, once it's gone, the card in focus
// shown big on the stage (PickShow; the user's: not behind it)
void GameShows::updatePick() {
  // (a home's star: once the die has landed on it, not while it's still
  // to come out or spinning, as the picker's banner then swept by under it)
  const bool dieLanded = !homePay_.choiceStillToShow(showsNow());
  const std::optional<Pickers::ResourceChoice> open =
      bottomScreen_ ? bottomScreen_->resourceChoice() : std::nullopt;
  // (not salvage's: its picks show over its find, SalvageShow; nor one
  // just answered, opened again by a state from before the answer)
  const bool answered = open && answered_ && answered_->sameAs(*open);
  const bool choosing = playing_ && latest_ && latest_->yourMove && open && !open->movePerPick &&
                        bottomScreen_->mode() == BottomScreen::Mode::Resources && dieLanded &&
                        !answered;
  if (!choosing) {
    // (your move made: the choice answered)
    if (bannerFor_ && latest_ && !latest_->yourMove)
      answered_ = bannerFor_;
    // (the choice made: its banner goes, its question answered, rather than
    // sweeping on under the card it brought)
    if (bannerFor_ && banner_.moving(gameNow())) {
      banner_.hurry(gameNow());
      bannerHurried();
    }
    std::erase_if(bannersWaiting_, [](const WaitingBanner &waiting) { return waiting.forChoice; });
    bannerFor_.reset();
    pick_.show(std::nullopt, showsNow());
    return;
  }
  const Pickers::ResourceChoice &choice = *open;
  if (!bannerFor_ || !bannerFor_->sameAs(choice)) {
    bannerFor_ = choice;
    pick_.show(std::nullopt, showsNow()); // (the last choice's card gone)
    showBanner("CHOOSE A RESOURCE", std::string(choice.title), Palette::kHighlight,
               AfterWords::Nothing, true);
  }
  pick_.show(banner_.moving(gameNow()) ? std::nullopt : bottomScreen_->resourceInFocus(),
             showsNow());
}

// Your cards gained shown once nothing that brings them is still showing
// (the roll's pay, the home's, choosing one, a discovery)
void GameShows::updateHand() {
  const double t = showsNow();
  const bool busy = showsPlaying() || rollPay_.waiting() || pick_.at(t) || bannerFor_ ||
                    cards_.showing(t) || salvage_.on();
  if (hand_.waiting() && !hand_.showing(t) && !busy)
    hand_.start(t);
}

void GameShows::updateCardPlay() { cardPlay_.update(showsNow()); }

void GameShows::updateHomePay() { homePay_.update(showsNow()); }

// A discovery's close-up drawn before it starts, the map drawn again as
// its tile fades in
void GameShows::updateDiscovery() {
  // (what a ship turned over waits for its close-up to end: the camera back)
  if (closeUpPlaying())
    discovery_.waitFor(showsNow());
  const DiscoveryShow::Step step = discovery_.update(showsNow(), hooks_.closeUpTile);
  if (step.redrawMap)
    touchChanged_ = true;
}

// Salvage over its find's tile (SalvageShow): the show begins once the
// find's words are in (the picker with it: choiceWaits); your picks
// followed as you make them; once its cards have landed, the find's tile
// let go back down
void GameShows::updateSalvage() {
  const double t = showsNow();
  if (!discovery_.choiceStillToShow(t))
    salvage_.begin(t);
  if (bottomScreen_ && bottomScreen_->mode() == BottomScreen::Mode::Resources &&
      bottomScreen_->resourceChoice() && bottomScreen_->resourceChoice()->movePerPick)
    salvage_.choosing(bottomScreen_->resourcesPicked(), t);
  salvage_.update(t);
  if (!salvage_.on())
    discovery_.release(t);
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
  const bool stillToShow =
      discovery_.choiceStillToShow(t) || homePay_.choiceStillToShow(t) || dealt_.dealing(t);
  // (a banner from before: not the choice's own, CHOOSE A RESOURCE)
  const bool bannerBefore = banner_.moving(gameNow()) && !bannerFor_;
  return stillToShow || showsPlayingButTheDeal() || bannerBefore;
}

bool GameShows::yourChoiceWaits() const {
  // (an offer to you: answered once its banner has been read and its trade
  // screen is down, as a person answers it; answered at once, its B ended
  // the banner in the frame it came in)
  const double g = gameNow();
  if (playing_ && bottomScreen_ && bottomScreen_->trade().answering() &&
      (tradeArrival_.moving(g) || banner_.moving(g)))
    return true;
  // (a choice of resources: once its banner has been read, as a person
  // answers it; answered at once, its banner went in the frame it came in)
  if (playing_ && bannerFor_ &&
      (banner_.moving(g) || std::ranges::any_of(bannersWaiting_, &WaitingBanner::forChoice)))
    return true;
  if (!playing_ || !latest_ || !latest_->yourMove || !choiceWaits())
    return false;
  const State &state = latest_->state;
  return Pickers::resourceChoiceOf(state, latest_->moves).has_value() ||
         keepChoiceOf(state, latest_->moves).has_value();
}

// ------------------------------------------------------------ Holding

void GameShows::holdFor(Hold why, bool on) {
  const auto bit = static_cast<std::uint8_t>(why);
  const std::uint8_t before = holds_;
  holds_ = on ? static_cast<std::uint8_t>(holds_ | bit) : static_cast<std::uint8_t>(holds_ & ~bit);
  gameClock_.setPaused(youPaused_ || held(Hold::Menu) || held(Hold::Info), now_);
  if ((before == 0) != (holds_ == 0))
    sendHold();
}

void GameShows::togglePaused() {
  youPaused_ = !youPaused_;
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
  const double t = showsNow();
  const bool toComeHolds = !stageWaitsForGame();
  holdFor(Hold::Discovery,
          (toComeHolds && discovery_.waiting() && !discovery_.waitingForChoice(t)) ||
              salvage_.holding());
  holdFor(Hold::HomePay, toComeHolds && homePay_.current() && !homePay_.waitingForGame(t));
  holdFor(Hold::RollPay, rollPay_.waiting() || rollPay_.moving(t));
  holdFor(Hold::CardPlay, toComeHolds && cardPlay_.current() != nullptr);
  holdFor(Hold::Stage, (latest_ && piecesMoving()) || banner_.moving(gameNow()) ||
                           (toComeHolds && !bannersWaiting_.empty()));
}

// Whether a show over the board has the stage, from its start until it's
// done, its pauses for the game too: a discovery (a find and its salvage's
// cards are one), a home's pay (its die out, waiting for the star's choice
// or the next roll as well), a card played. Counted only while they moved,
// a show paused for a choice gave the stage away: a tile turned over took
// it from a home's die waiting for the star's choice, and a banner started
// in the pause between salvage's cards, each then covered
bool GameShows::onStage(ShowKind kind) const {
  const double t = showsNow();
  switch (kind) {
  case ShowKind::Discovery:
    return discovery_.moving(t) || salvage_.onStage(t);
  case ShowKind::HomePay:
    return homePay_.moving(t) && homePay_.out(); // (due, not out yet: it can still wait)
  case ShowKind::CardPlay:
    return cardPlay_.moving(t);
  default:
    return false;
  }
}

// Whether the show on the stage waits for a move in the game: a home's die
// for the star's choice or the next roll, a find for salvage's picks
bool GameShows::stageWaitsForGame() const {
  const double t = showsNow();
  return homePay_.waitingForGame(t) || (discovery_.waitingForChoice(t) && !salvage_.holding());
}

// Whether a banner must wait for the stage: a show has it, but for a home's
// die waiting for the game (a banner is drawn over it: the star's choice,
// the turn's)
bool GameShows::stageTaken() const {
  return onStage(ShowKind::Discovery) || onStage(ShowKind::CardPlay) ||
         (onStage(ShowKind::HomePay) && !homePay_.waitingForGame(showsNow()));
}

// A banner waits while a show has the stage, and while the dice are out (a
// bot's roll lands on its known faces, so the table can bring the next
// turn before they've settled: that turn's banner swept in over them and
// hid the roll as it came up)
bool GameShows::bannerMustWait() const { return stageTaken() || !roll_.idle(); }

// The cards dealt wait for the dice and their pay too: bought as a roll
// landed (the roll known to the table before its dice settle), they were
// thrown over the rolling dice and the pay's cards flew across them
bool GameShows::diceOrTheirPayOut() const {
  return !roll_.idle() || rollPay_.waiting() || rollPay_.moving(showsNow());
}

// A show still to start waits while another has the stage or a banner
// sweeps or waits its turn (they took turns before only by luck, each timed as it came: a
// home's die spun unseen under a discovery and then appeared half done)
void GameShows::takeTurn(ShowKind kind) {
  static constexpr std::array kOverTheBoard{ShowKind::Discovery, ShowKind::HomePay,
                                            ShowKind::CardPlay};
  const bool another = std::ranges::any_of(
      kOverTheBoard, [&](ShowKind other) { return other != kind && onStage(other); });
  // (a home's pay waits for a find still to come, from the last turn's
  // moves: else its die took the stage first, and its star's choice opened
  // over the find still to show. They come in one state when one person's
  // turn ends and the next person's starts, the console passed between)
  const double now = showsNow();
  const bool findFirst =
      kind == ShowKind::HomePay && discovery_.waiting() && !discovery_.waitingForChoice(now);
  // (the dice too: thrown, they're seen till they've gone)
  // (and banners waiting their turn, before it: they'd have run straight
  // on, ahead of it, before they waited their gap)
  const bool bannerFirst = banner_.moving(gameNow()) || !bannersWaiting_.empty();
  if (!another && !findFirst && !bannerFirst && roll_.idle())
    return;
  const double soon = now + 1e-6; // (not this frame)
  switch (kind) {
  case ShowKind::Discovery:
    discovery_.waitFor(soon);
    break;
  case ShowKind::HomePay:
    homePay_.waitFor(soon);
    break;
  case ShowKind::CardPlay:
    cardPlay_.waitFor(soon);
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
  if (banner_.moving(g) || bannerMustWait() || g < bannerFreeAt_ || !bannersWaiting_.empty()) {
    // (a waiting offer's banner replaced: its screen in place, not waiting
    // for words that won't come)
    std::erase_if(bannersWaiting_, [&](const WaitingBanner &waiting) {
      const bool offer = waiting.after == AfterWords::Trade;
      if (offer)
        tradeArrival_.skip();
      return offer;
    });
    bannersWaiting_.push_back({title, note, colour, after, forChoice});
    if (after == AfterWords::Trade)
      tradeArrival_.waitForBanner();
  } else {
    banner_.start(g, title, note, colour);
    afterWords(after);
  }
}

// The next banner waiting, once the stage is free, the banner before has
// gone and a moment has passed: one idea at a time, each given its beat
// (Lasseter, "Principles of Traditional Animation Applied to 3D Computer
// Animation", 2.4 Staging, p. 38)
void GameShows::startWaitingBanner() {
  const double g = gameNow();
  if (banner_.moving(g))
    bannerFreeAt_ = g + banner_.remaining(g) + kSecondsBetweenBanners;
  if (bannersWaiting_.empty() || banner_.moving(g) || bannerMustWait() || g < bannerFreeAt_)
    return;
  const WaitingBanner next = bannersWaiting_.front();
  bannersWaiting_.erase(bannersWaiting_.begin());
  banner_.start(g, {{next.title, next.note}}, next.colour);
  afterWords(next.after);
}

void GameShows::bannerHurried() {
  bannerFreeAt_ = std::min(bannerFreeAt_, gameNow() + kSecondsBetweenBanners);
}

void GameShows::afterWords(AfterWords after) {
  const std::optional<double> wordsIn = banner_.lastEntersAt();
  switch (after) {
  case AfterWords::Trade:
    // (after a slide that waits, its words have no time yet: in place at
    // once)
    if (wordsIn)
      tradeArrival_.after(*wordsIn - ScratchPadd::Banner::kWordsInAfter);
    else
      tradeArrival_.skip();
    break;
  case AfterWords::YourTurn:
    yourTurnAt_ = wordsIn;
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
  gameClock_.setPaused(youPaused_ || held(Hold::Menu) || held(Hold::Info), now_);
  if (hooks_.hold)
    hooks_.hold(holding());
}

// ------------------------------------------------------------- Your moves

// (sent once the board's pieces have landed: made while the last move's
// pieces still flew, it cut their flight and landing short)
void GameShows::play(const Action &move) {
  moveWaiting_ = move;
  sendYourMove();
  if (latest_)
    latest_->yourMove = false; // (until the game says it's yours again)
}

void GameShows::sendYourMove() {
  if (!moveWaiting_ || (latest_ && piecesMoving()))
    return;
  if (hooks_.play)
    hooks_.play(*moveWaiting_);
  moveWaiting_.reset();
}

void GameShows::takeConsole() {
  if (!passing() || taking_)
    return;
  taking_ = true; // (the curtain stays till the game comes as they see it)
  if (hooks_.takeConsole)
    hooks_.takeConsole();
}

void GameShows::followHolder(const TableSnapshot &snapshot) {
  taking_ = false;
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
  if (!outcome.play || !latest_ || !latest_->yourMove)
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
  if (!inGame_ || !latest_)
    return false;
  if (!roll_.idle() || firstRoll_.on() || lookingSince_ || celebration_)
    return true;
  if (piecesMoving())
    return true;
  if (banner_.moving(gameNow()) || // (not a prompt waiting for you)
      tradeArrival_.moving(gameNow()))
    return true;
  const double t = showsNow();
  return dealt_.dealing(t) || discovery_.moving(t) || salvage_.moving(t) || homePay_.moving(t) ||
         rollPay_.moving(t) || cardPlay_.moving(t);
}

// Every animation straight to its end frame (the user's: B, or every
// frame when Animations is Off)
void GameShows::skip(bool pressed) {
  if (log_)
    log_->skipped(pressed);
  // (the cards dealt waiting for the stage are still to come: thrown
  // afresh after, not part way)
  const bool dealtWaits = dealt_.on() && overBoard() != OverBoard::Dealt;
  // The shows: their clock on past any of their ends. Those not yet seen
  // moving in a frame (a home's pay after the banner, a discovery after the
  // ship's flight, the next card played; one due this very moment too, B
  // pressed before its first frame) start afresh after it: B ends what's
  // animating, not what's to come (jumped past too, a home's pay skipped by
  // B on the banner before it showed its die at its end, or not at all)
  static constexpr double kPastAnyShow = 30;
  showClock_.skipAhead(kPastAnyShow);
  discovery_.waitFor(showsNow());
  homePay_.waitFor(showsNow());
  cardPlay_.waitFor(showsNow());
  // Who goes first: each die set down and the order read
  if (lookingSince_)
    startFirstRoll();
  for (int i = 0; i < 16 && firstRoll_.on() && !firstRoll_.done(showsNow()); ++i)
    firstRoll_.hurry(showsNow());
  if (firstRoll_.done(showsNow()))
    endFirstRoll();
  // The board's pieces where they were going, the camera easing back, the
  // turn's banner gone
  motionStarted_ = std::min(motionStarted_, gameNow() - 2 * closeUp_.boardMoving());
  heldUntil_ = -1;
  banner_.hurry(gameNow()); // (a prompt waiting for you stays)
  bannerHurried();          // (those waiting still to come, each after its gap)
  tradeArrival_.skip();     // (the trade screen in place)
  const bool wasRolling = roll_.stage() == RollDice::Stage::Rolling;
  roll_.skip(gameNow());
  // (only the ending's sound of what was cut short: the roll)
  soundDice(wasRolling);
  if (dealtWaits)
    dealt_.waitFor(showsNow());
  for (SoundTimeline *timeline : {&flightSounds_, &cardPlaySounds_, &dealtSounds_, &piecesSounds_,
                                  &discoverySounds_, &homePaySounds_})
    timeline->skipped();
}

void GameShows::tradeScreenInPlace() {
  tradeArrival_.skip();
  touchChanged_ = true;
}

bool GameShows::closeUpPlaying() const { return latest_ && closeUp_.watched && piecesMoving(); }

bool GameShows::endCloseUp() {
  heldUntil_ = -1; // (the camera back now, unless you've picked a ship)
  if (!closeUpPlaying())
    return false;
  if (log_)
    log_->skipped(true);
  motionStarted_ = gameNow() - 2 * closeUp_.boardMoving();
  piecesSounds_.skipped();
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
  celebration_.emplace(ships, colonies, showsNow());
  sound(SoundMoment::Fanfare, {.show = ShowKind::Celebration});
}

bool GameShows::celebrationOver() const { return celebration_ && celebration_->over(showsNow()); }

// ------------------------------------------------------- What shows

GameShows::OverBoard GameShows::overBoard() const {
  const double t = showsNow();
  if (firstRoll_.on() && latest_)
    return OverBoard::FirstRoll;
  if (others_.showing(t) && latest_ && others_.which() >= 0)
    return OverBoard::OtherPlayers;
  if (discovery_.moving(t))
    return OverBoard::Discovery;
  if (salvage_.moving(t) && latest_)
    return OverBoard::Salvage;
  if (pick_.at(t) && latest_ && bottomScreen_ && bottomScreen_->resourceChoice())
    return OverBoard::Pick;
  if (homePay_.moving(t) && latest_)
    return OverBoard::HomePay;
  if (cardPlay_.moving(t) && latest_)
    return OverBoard::CardPlay;
  if (dealt_.on() && !diceOrTheirPayOut())
    return OverBoard::Dealt;
  return OverBoard::Hud;
}

bool GameShows::showsPlaying() const { return showsPlayingButTheDeal() || dealt_.on(); }

// (the cards dealt wait for your choice: on till it's made)
bool GameShows::showsPlayingButTheDeal() const {
  const double t = showsNow();
  const bool homePay = homePay_.moving(t) && !homePay_.waitingForGame(t);
  // (a find waiting for its choice: the game goes on, for it to be made)
  const bool discovery = discovery_.moving(t) && !discovery_.waitingForChoice(t);
  return !roll_.idle() || piecesMoving() || discovery || salvage_.moving(t) || homePay ||
         rollPay_.moving(t) || cardPlay_.moving(t) || firstRoll_.on();
}

bool GameShows::moving() const {
  const double t = showsNow();
  return showsPlaying() || banner_.moving(gameNow()) || cards_.moving(t) || others_.moving(t) ||
         outlineMovedAt_ || scorePops_.popping(t) || celebration_ || pick_.moving(t) ||
         hand_.moving(t) || hud_.moving(t) || (turnLine() && turnLine()->shown < 1) ||
         camera_.away();
}

// A turn just ended (the table's count of them up since the last
// snapshot): told in a line for a while, if it was a bot's. Not the
// game's last: the win says what came of it
void GameShows::noteTurnEnded(const TableSnapshot &snapshot) {
  const bool ended = snapshot.turnsEnded > turnsSeen_ && !snapshot.turns.empty();
  turnsSeen_ = snapshot.turnsEnded;
  if (!ended || Game::isOver(snapshot.state))
    return;
  const TurnLog::Turn &turn = snapshot.turns.back();
  if (you() >= 0 && turn.player == you())
    return;
  turnLine_ = turn;
  turnLineAt_ = gameNow();
}

std::optional<GameShows::TurnLine> GameShows::turnLine() const {
  if (!turnLine_)
    return std::nullopt;
  const double age = gameNow() - turnLineAt_;
  if (age < 0 || age >= kSecondsTurnLine)
    return std::nullopt;
  const double in = std::min(age, kSecondsTurnLine - age) / kSecondsTurnLineFade;
  return TurnLine{&*turnLine_, static_cast<float>(std::min(1.0, in))};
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
    return discovery_.goingBack(t);
  case OverBoard::HomePay:
    return homePay_.goingBack(t);
  default:
    return false;
  }
}

std::optional<float> GameShows::outlineRow() const {
  if (!outlineMovedAt_ || !latest_)
    return std::nullopt;
  const float moved = ScratchPadd::Motion::along(ScratchPadd::Motion::Curve::EaseInOut,
                                                 static_cast<float>(showsNow() - *outlineMovedAt_) /
                                                     kSecondsOutline);
  if (moved >= 1)
    return std::nullopt;
  const auto from = static_cast<float>(outlineFrom_);
  return from + (static_cast<float>(latest_->state.turn) - from) * moved;
}

bool GameShows::takeTouchChanged() { return std::exchange(touchChanged_, false); }

// --------------------------------------------------------- The sounds

void GameShows::answerTouch(bool refused) {
  sound(refused ? SoundMoment::No : SoundMoment::Tap);
  if (idleSince_)
    idleSince_ = now_; // (not idle: the hint's wait starts again)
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
  const auto follow = [&](SoundTimeline &timeline, std::optional<double> key,
                          const std::vector<SoundMark> &marks, double clock) {
    timeline.follow(key, off ? std::vector<SoundMark>{} : marks, clock, *sounds_, now, botsTurn_);
  };
  follow(flightSounds_, rollPay_.waiting() ? std::nullopt : std::optional(rollPay_.startAt()),
         rollPay_.soundMarks(you()), t);
  follow(cardPlaySounds_, cardPlay_.startedAt(), cardPlay_.soundMarks(), t);
  follow(dealtSounds_, dealt_.on() ? std::optional(dealt_.thrownAt()) : std::nullopt,
         dealt_.soundMarks(), t);
  follow(discoverySounds_, discovery_.moving(t) ? discovery_.startsAt() : std::nullopt,
         discovery_.soundMarks(), t);
  follow(homePaySounds_, homePay_.moving(t) ? std::optional(homePay_.outAt()) : std::nullopt,
         homePay_.soundMarks(), t);
  // (a point's or a badge's: whose it is says how loud, not whose turn)
  scoreSounds_.follow(scorePops_.soundKey(t),
                      off ? std::vector<SoundMark>{} : scorePops_.soundMarks(you()), t, *sounds_,
                      now);
  // (a banner as it shows: one replaced before it showed is never heard)
  const double g = gameNow();
  const std::optional<double> banner =
      banner_.showing(g) ? banner_.startedAt() : std::optional<double>();
  std::vector<SoundMark> sweep;
  if (banner) {
    addMark(sweep, {.at = *banner, .moment = SoundMoment::Banner});
    // (your turn's: its figure as the words ease in)
    if (yourTurnAt_ && *yourTurnAt_ >= *banner)
      for (std::size_t i = 0; i < kYourTurnSteps.size(); ++i)
        addMark(sweep, {.at = *yourTurnAt_ + ScratchPadd::Banner::kWordsIn / 2 +
                              kYourTurnBeat * static_cast<double>(i),
                        .moment = SoundMoment::YourTurn,
                        .pitch = pitchOfSteps(kYourTurnSteps[i])});
  }
  follow(bannerSounds_, banner, sweep, g);
  // (heard only while its pieces move: B, or the next move's pieces in
  // their place, takes what's still to come with them)
  std::vector<SoundMark> pieces;
  // (on its flight's time: after a close-up's way in, as long as it flies)
  const double takeOff = motionStarted_ + closeUp_.lead;
  if (motion_.shipsFly())
    addMark(pieces, {.at = takeOff, .moment = SoundMoment::Flight});
  if (motion_.blockadeFlies())
    addMark(pieces, {.at = takeOff, .moment = SoundMoment::Flight, .pitch = kBlockadePitch});
  if (motion_.builds())
    addMark(pieces,
            {.at = takeOff + BoardMotion::kLanded * closeUp_.flight, .moment = SoundMoment::Build});
  follow(piecesSounds_, piecesMoving() ? std::optional(motionStarted_) : std::nullopt, pieces, g);
}

// --------------------------------------------------------- The log

std::array<ShowSeen, kShowKinds> GameShows::seen() const {
  const double t = showsNow(), g = gameNow();
  const double gameRate = gameClock_.paused() ? 0 : gameClock_.rate();
  const double showsRate = showClock_.rate();
  const OverBoard top = overBoard();
  const bool covered = others_.inPlace(t); // (the board itself under a panel)
  std::array<ShowSeen, kShowKinds> seen{};
  const auto at = [&](ShowKind kind) -> ShowSeen & {
    ShowSeen &one = seen[static_cast<std::size_t>(kind)];
    one.kind = kind;
    return one;
  };
  {
    ShowSeen &banner = at(ShowKind::Banner);
    banner.on = banner_.showing(g);
    banner.moving = banner.on;
    banner.visible = top == OverBoard::Hud || top == OverBoard::Pick ||
                     (top == OverBoard::HomePay && homePay_.waitingForGame(t));
    banner.key = banner_.startedAt().value_or(0);
    banner.elapsed = g - banner.key;
    banner.rate = gameRate;
  }
  {
    ShowSeen &dice = at(ShowKind::Dice);
    dice.on = dice.moving = !roll_.idle();
    // (under a show drawn over the board, a discovery's dimming, it's hidden)
    dice.visible = !others_.showing(t) && (top == OverBoard::Hud || top == OverBoard::Pick);
    dice.key = roll_.thrownAt();
    dice.elapsed = g - dice.key;
    dice.rate = gameRate;
  }
  {
    ShowSeen &pieces = at(ShowKind::Pieces);
    pieces.on = pieces.moving = latest_ && piecesMoving();
    pieces.visible = !covered;
    pieces.key = motionStarted_;
    pieces.elapsed = g - motionStarted_;
    pieces.rate = gameRate;
  }
  {
    ShowSeen &discovery = at(ShowKind::Discovery);
    discovery.on = discovery_.waiting();
    discovery.moving = discovery_.moving(t);
    discovery.visible = top == OverBoard::Discovery;
    if (const Discovery::Found *found = discovery_.current())
      discovery.key = (found->hex.q + 50) * 100 + (found->hex.r + 50);
    discovery.elapsed = t - discovery_.startsAt().value_or(t);
    discovery.rate = showsRate;
  }
  {
    ShowSeen &salvage = at(ShowKind::Salvage);
    salvage.on = salvage_.on();
    salvage.moving = salvage_.moving(t);
    salvage.visible = top == OverBoard::Discovery || top == OverBoard::Salvage;
    salvage.key = 1; // (one at a time, each from its start to its cards landed)
    salvage.rate = showsRate;
  }
  {
    ShowSeen &home = at(ShowKind::HomePay);
    home.on = homePay_.current() != nullptr;
    home.moving = homePay_.moving(t) && !homePay_.waitingForGame(t);
    home.visible = top == OverBoard::HomePay;
    home.key = homePay_.outAt();
    home.elapsed = t - homePay_.outAt();
    home.rate = showsRate;
  }
  {
    ShowSeen &flights = at(ShowKind::CardFlights);
    flights.moving = rollPay_.moving(t);
    flights.on = rollPay_.waiting() || flights.moving;
    flights.visible = flights.moving;
    flights.key = rollPay_.waiting() ? -1 : rollPay_.startAt();
    flights.elapsed = t - rollPay_.startAt();
    flights.rate = showsRate;
  }
  {
    ShowSeen &play = at(ShowKind::CardPlay);
    play.on = cardPlay_.current() != nullptr;
    play.moving = cardPlay_.moving(t);
    play.visible = top == OverBoard::CardPlay;
    play.key = cardPlay_.startedAt().value_or(-1);
    play.elapsed = t - cardPlay_.startedAt().value_or(t);
    play.rate = showsRate;
  }
  {
    ShowSeen &dealt = at(ShowKind::Dealt);
    dealt.on = dealt_.on();
    // (held at its start while the stage isn't its own: DealtShow::waitFor)
    dealt.moving = dealt_.on() && top == OverBoard::Dealt;
    dealt.visible = dealt.moving;
    dealt.elapsed = dealt_.seconds(t);
    dealt.key = dealt_.thrownAt();
    dealt.rate = showsRate;
  }
  {
    ShowSeen &first = at(ShowKind::FirstRoll);
    first.on = first.moving = firstRoll_.on();
    first.visible = top == OverBoard::FirstRoll;
    first.key = firstRoll_.startedAt();
    first.elapsed = t - first.key;
    first.rate = showsRate;
  }
  {
    ShowSeen &hand = at(ShowKind::Hand);
    hand.moving = hand_.showing(t);
    hand.on = hand_.queued() || hand.moving;
    hand.visible = hand.moving && !cards_.showing(t);
    hand.key = hand_.startedAt().value_or(-1);
    hand.elapsed = t - hand_.startedAt().value_or(t);
    hand.rate = showsRate;
  }
  {
    ShowSeen &party = at(ShowKind::Celebration);
    party.on = party.moving = party.visible = celebration_.has_value();
    party.key = 1;
    party.rate = showsRate;
  }
  return seen;
}

void GameShows::log() {
  if (!log_)
    return;
  const auto seconds = [](RealClock::duration d) {
    return std::chrono::duration<double>(d).count();
  };
  const double now = seconds(now_.time_since_epoch());
  const double step = seconds(now_ - lastFrame_);
  ShowKind onTop = ShowKind::Banner;
  switch (overBoard()) {
  case OverBoard::FirstRoll:
    onTop = ShowKind::FirstRoll;
    break;
  case OverBoard::Discovery:
    onTop = ShowKind::Discovery;
    break;
  case OverBoard::Salvage:
    onTop = ShowKind::Salvage;
    break;
  case OverBoard::HomePay:
    onTop = ShowKind::HomePay;
    break;
  case OverBoard::CardPlay:
    onTop = ShowKind::CardPlay;
    break;
  case OverBoard::Dealt:
    onTop = ShowKind::Dealt;
    break;
  case OverBoard::OtherPlayers:
  case OverBoard::Pick:
  case OverBoard::Hud:
    break;
  }
  const auto all = seen();
  log_->frame(now, step, all, onTop);
}

} // namespace CosmicHex::Handheld
