#include <CosmicHex/Handheld/ScriptedGame.hpp>

#include <CosmicHex/Handheld/PlayerNames.hpp>
#include <CosmicHex/Handheld/ShowTimes.hpp>

#include <SeededRandom/Seed.hpp>

#include <chrono>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace CosmicHex::Handheld {

namespace {

constexpr int kWidth = 256, kHeight = 192; // (a DS's screens)

// Who sits where: the people in the first seats, not named (one: "You";
// several: by their seats' colours, as the app's unnamed are), bots after
Seating seatingFor(const ScriptedGameSettings &settings) {
  return Seating::of(settings.players,
                     std::vector<std::string>(static_cast<std::size_t>(settings.people)));
}

// The players' names, as the app's (PlayerNames::forGame)
PlayerNames namesFor(const ScriptedGameSettings &settings) {
  return PlayerNames::forGame(seatingFor(settings), settings.seed);
}

TableSettings tableFor(const ScriptedGameSettings &settings) {
  TableSettings table{.seats = seatingFor(settings).seats,
                      .botIterations = settings.botIterations,
                      .seed = settings.seed};
  table.players = settings.players;
  table.board = boardChoices(settings.players).front().board; // (the setup's default)
  table.physicsDice = true; // (thrown on the stage, as the app's are)
  table.winPoints = settings.winPoints;
  table.exhaustHomesAt = settings.exhaustHomesAt;
  table.cast = namesFor(settings).cast();
  return table;
}

// What a choice opening on the touch panel now would cover, still showing
// on the top screen (nothing: the stage is still), told apart from the
// shows' own rule (GameShows::choiceWaits), so a change there that let a
// choice open early is caught
std::optional<std::string> stillShowing(const GameShows &shows) {
  const double t = shows.showsNow(), g = shows.gameNow();
  if (!shows.roll().idle())
    return "the dice";
  if (shows.homePay().current() && !shows.homePay().waitingForGame(t))
    return "a home's die";
  if (shows.discovery().waiting() && !shows.discovery().waitingForChoice(t))
    return "a find";
  if (shows.cardPlay().moving(t))
    return "a card played";
  const std::vector<Art::Card> &dealt = shows.dealt().cards();
  if (shows.dealt().on() && !dealt.empty() && shows.dealt().turned(dealt.size() - 1, t) < 1)
    return "the cards dealt";
  // (a banner from before: the choice's own starts as it opens)
  const std::optional<double> banner = shows.banner().startedAt();
  if (shows.banner().moving(g) && banner && *banner < g)
    return "a banner";
  return std::nullopt;
}

} // namespace

ScriptedGame::ScriptedGame(const ScriptedGameSettings &settings)
    : settings_(settings), table_(tableFor(settings)),
      seats_(table_.settings().seats, settings.players), shows_(static_cast<float>(kWidth), at(0)),
      screen_(kWidth, kHeight),
      map_(kWidth, kHeight, ScratchPadd::TextureRecipe::Smoothing::Coarse),
      player_(settings.seed, settings.buttonsOnly),
      impatient_(SeededRandom::Seed::mixedFrom(settings.seed).stream("impatience")),
      sounds_(settings.seed) {
  screen_.setMap(&map_);
  shows_.setBottomScreen(&screen_);
  shows_.setLog(&log_);
  sounds_.setLog(&soundLog_); // (no AudioPadd: logged, and heard if listened to)
  sounds_.setSettings({.quieterBots = settings.quieterBots});
  shows_.setSounds(&sounds_);
  shows_.setAnimations(settings.animations);
  shows_.setBots(settings.bots);
  Tips tips;
  tips.setOn(settings.tips);
  shows_.setTips(tips);
  // What the shows ask of the app, sent to the table as messages
  shows_.setHooks({.hold =
                       [this](bool held) {
                         post([this, held] {
                           tableHeld_ = held;
                           sendSnapshot(now_);
                         });
                       },
                   .play =
                       [this](const Action &move) {
                         post([this, move] {
                           if (!table_.play(move))
                             return;
                           table_.playDraws();
                           sendSnapshot(now_);
                         });
                       },
                   .diceRolled =
                       [this](int first, int second) {
                         post([this, first, second] {
                           if (!table_.rollDice(first, second))
                             return;
                           table_.playDraws();
                           sendSnapshot(now_);
                         });
                       },
                   .closeUpTile = {},
                   .tipsSeen = {},
                   .takeConsole =
                       [this] {
                         post([this] {
                           if (!seats_.take(table_))
                             return;
                           ++passes_;
                           sendSnapshot(now_);
                         });
                       }});
  // The game starts held, the board come down (the app's descent isn't
  // drawn here): a moment to look at it, then who goes first
  screen_.setNames(namesFor(settings));
  shows_.startGame(settings.people > 0, namesFor(settings), true);
  shows_.boardDown();
  sendSnapshot(0);
  nextMove_ = secondsBetweenMoves();
}

void ScriptedGame::listen(GameSounds::Send send, GameSounds::SendTune sendTune,
                          GameSounds::SendStop sendStop) {
  sounds_.setSend(std::move(send));
  sounds_.setSendTune(std::move(sendTune));
  sounds_.setSendStop(std::move(sendStop));
}

ScriptedGame::Time ScriptedGame::at(double seconds) const {
  return Time{} +
         std::chrono::duration_cast<Time::duration>(std::chrono::duration<double>(seconds));
}

void ScriptedGame::post(std::function<void()> message) {
  messages_.push_back({now_ + settings_.messageSeconds, std::move(message)});
}

// The table as it is, on its way to the screens (TablePadd::sendSnapshot)
void ScriptedGame::sendSnapshot(double arrives) {
  snapshots_.push_back({arrives + settings_.messageSeconds,
                        snapshotOf(table_, playedSent_, tableHeld_, settings_.seed, seats_)});
  for (const std::string &secret : secretsIn(snapshots_.back().snapshot, settings_.people > 0))
    secrets_.push_back(std::to_string(now_) + "s " + secret);
  playedSent_ = table_.played().size();
  // (TablePadd: its own next move a move's time after any state it sends)
  nextMove_ = std::max(nextMove_, arrives + secondsBetweenMoves());
}

// The table's thread: messages answered between its moves; a move each
// secondsBetweenMoves once the last is done, unless held (TablePadd::repeat)
void ScriptedGame::runTable() {
  while (now_ >= tableBusyUntil_ && !messages_.empty() && messages_.front().at <= now_) {
    const std::function<void()> act = std::move(messages_.front().act);
    messages_.pop_front();
    act();
  }
  if (now_ < tableBusyUntil_ || now_ < nextMove_)
    return;
  nextMove_ = now_ + secondsBetweenMoves();
  if (tableHeld_ || table_.over() || table_.waitingForPerson())
    return;
  // (a bot's search takes its time; the dealer's draws none)
  const bool searched = table_.playOn() == TableGame::Made::PlayerMove;
  const double done = now_ + (searched ? settings_.thinkSeconds / rateOf(settings_.bots) : 0);
  tableBusyUntil_ = done;
  nextMove_ = done + secondsBetweenMoves();
  sendSnapshot(done);
}

bool ScriptedGame::tradeArriving() const {
  return screen_.mode() == BottomScreen::Mode::Trade &&
         shows_.tradeArrival().moving(shows_.gameNow());
}

bool ScriptedGame::putTradeScreenInPlace() {
  if (!tradeArriving())
    return false;
  ++tradeScreensPutInPlace_;
  shows_.answerTouch();
  shows_.tradeScreenInPlace();
  return true;
}

void ScriptedGame::apply(const ScriptedInput &input) {
  ++inputs_;
  // (the console passed to the next person: the touch, or A, takes it)
  if (shows_.passing() &&
      (input.kind == ScriptedInput::Kind::Tap ||
       (input.kind == ScriptedInput::Kind::Press && input.key == BottomScreen::Key::Confirm))) {
    taps_ += input.kind == ScriptedInput::Kind::Tap ? 1 : 0;
    shows_.answerTouch();
    shows_.takeConsole();
    return;
  }
  // (as the app's: any press while a roll's number shows moves the game on,
  // and does nothing else)
  if (shows_.goOnFromRoll()) {
    taps_ += input.kind == ScriptedInput::Kind::Tap ? 1 : 0;
    shows_.answerTouch();
    return;
  }
  if (input.kind == ScriptedInput::Kind::Tap) {
    ++taps_;
    // (a tip showing: the touch closes it, and does nothing else)
    if (shows_.closeTip()) {
      shows_.answerTouch();
      return;
    }
    // (as the app's: the trade screen still coming down put in place, and
    // the touch used for nothing else)
    if (putTradeScreenInPlace())
      return;
    // (as the app's tapBoard: the board's spot under it, when the board
    // shows; the touch answered at once)
    const bool board = screen_.mode() == BottomScreen::Mode::Board ||
                       screen_.mode() == BottomScreen::Mode::Placing;
    const auto spot = board ? map_.at(input.x, input.y) : std::nullopt;
    const BottomScreen::Outcome outcome = screen_.tap(input.x, input.y, spot);
    shows_.answerTouch(outcome);
    shows_.use(outcome);
    return;
  }
  if (input.kind != ScriptedInput::Kind::Press)
    return;
  // (as the app's buttons: B skips what's animating; A throws your dice,
  // unless the board's pointer is on another button; the board's buttons
  // work while your roll waits)
  if (input.key == BottomScreen::Key::Back && shows_.skippable()) {
    shows_.skip(true);
    return;
  }
  // (A while a tip shows: it's closed, and nothing else)
  if (input.key == BottomScreen::Key::Confirm && shows_.closeTip()) {
    shows_.answerTouch();
    return;
  }
  if (input.key == BottomScreen::Key::Confirm && shows_.yourRollWaits() && screen_.confirmRolls()) {
    shows_.answerTouch();
    shows_.askRoll();
    return;
  }
  if (screen_.looking() ||
      (shows_.latest() && (shows_.latest()->yourMove || shows_.yourRollWaits()))) {
    if (putTradeScreenInPlace()) // (as the app's buttons)
      return;
    const BottomScreen::Outcome outcome = screen_.press(input.key);
    shows_.answerPress(outcome);
    shows_.use(outcome);
  }
}

bool ScriptedGame::frame() {
  if (over_)
    return false;
  now_ += settings_.frameSeconds;
  shows_.setNow(at(now_));
  runTable();
  while (!snapshots_.empty() && snapshots_.front().arrives <= now_) {
    const TableSnapshot snapshot = std::move(snapshots_.front().snapshot);
    snapshots_.pop_front();
    shows_.arrive(snapshot);
    if (snapshot.state.winner >= 0 && !shows_.celebrating()) {
      if (settings_.animations == Animations::Off)
        over_ = true;
      else
        shows_.celebrate(snapshot.state);
    }
  }
  screen_.setTime(now_, shows_.showsNow());
  noteChoiceOpening();
  if (onFrame_)
    onFrame_(*this);
  // The player: B now and then while something animates (when impatient),
  // and a touch or a button every so often on their move
  if (settings_.people > 0 && settings_.impatience > 0 && now_ >= nextInput_ &&
      shows_.skippable() &&
      impatient_.below(100) < static_cast<std::uint64_t>(settings_.impatience)) {
    apply({.kind = ScriptedInput::Kind::Press, .key = BottomScreen::Key::Back});
    nextInput_ = now_ + settings_.tapSeconds;
  }
  // (a person waits for what's playing over the board to finish, but for
  // the cards dealt, which wait for them to keep one; and for a choice
  // still to open)
  const bool waitForShows =
      (shows_.showsPlaying() && !shows_.dealt().on()) || shows_.yourChoiceWaits();
  if (settings_.people > 0 && shows_.latest() && now_ >= nextInput_ && !waitForShows) {
    const ScriptedInput input =
        player_.next(*shows_.latest(), screen_, map_, shows_.yourRollWaits());
    if (input.kind != ScriptedInput::Kind::None) {
      apply(input);
      nextInput_ = now_ + settings_.tapSeconds;
    }
  }
  modeSeen_ = screen_.mode(); // (what the player's input opened: theirs)
  shows_.frame();
  noteChoiceOpening();
  if (shows_.celebrationOver()) {
    shows_.endCelebration();
    over_ = true;
  }
  if (now_ >= settings_.mostSeconds)
    over_ = true;
  if (over_)
    log_.finish(now_);
  return !over_;
}

// A choice the rules ask for (not one the player opened: the cards'
// pickers) just opened on the touch panel: early if a show it follows
// still plays
void ScriptedGame::noteChoiceOpening() {
  using Mode = BottomScreen::Mode;
  const Mode mode = screen_.mode();
  const bool opened = mode != modeSeen_ && (mode == Mode::Resources || mode == Mode::Keep);
  modeSeen_ = mode;
  if (!opened)
    return;
  ++choicesOpened_;
  if (const auto under = stillShowing(shows_))
    choicesEarly_.push_back(std::to_string(now_) + "s " +
                            (mode == Mode::Keep ? "the cards to keep" : "the resource picker") +
                            " opened over " + *under);
}

void ScriptedGame::run() {
  while (frame()) {
  }
}

} // namespace CosmicHex::Handheld
