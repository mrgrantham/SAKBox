// SeatTable.cpp - a networked game as one seat follows it (SeatTable.hpp).
#include <CosmicHex/NetPlay/SeatTable.hpp>

#include <CosmicHex/Handheld/PlayerNames.hpp>
#include <CosmicHex/Views.hpp>

#include <ActionLog/ActionLog.hpp>
#include <GameBots/Bots.hpp>

#include <algorithm>
#include <type_traits>
#include <utility>
#include <variant>

namespace CosmicHex::NetPlay {

SeatTable::SeatTable(SeatSettings settings, Send send)
    : settings_(std::move(settings)), send_(std::move(send)) {}

void SeatTable::linked(bool seated, Clock::time_point now) {
  if (seated == linked_)
    return;
  linked_ = seated;
  if (!seated) {
    lostSince_ = now;
    return;
  }
  lostSince_.reset();
  if (pending_)
    moveNotTaken(); // (lost with the link)
  if (end_ == End::NotSeated)
    return; // (nor will it be, till it's joined again)
  send_(Hello{.rulesVersion = settings_.rulesVersion,
              .name = settings_.name,
              .token = started_ ? start_.token : settings_.token});
}

void SeatTable::receive(const ToSeat &message, Clock::time_point now) {
  if (end_ == End::NotSeated)
    return;
  std::visit(
      [&](const auto &m) {
        using T = std::decay_t<decltype(m)>;
        if constexpr (std::is_same_v<T, LobbyState>)
          lobby_ = m;
        else if constexpr (std::is_same_v<T, Start>)
          begin(m);
        else if constexpr (std::is_same_v<T, Move>)
          follow(m, now);
        else if constexpr (std::is_same_v<T, MovesLog>)
          replay(m, now);
        else if constexpr (std::is_same_v<T, Refused>) {
          refusals_.push_back(m);
          if (pending_ && pending_->after == m.after && pending_->action == m.action)
            moveNotTaken();
        } else if constexpr (std::is_same_v<T, NotSeated>) {
          end_ = End::NotSeated;
          why_ = m.why;
        } else if constexpr (std::is_same_v<T, Status>) {
          status_ = m;
          if (comingIn_)
            gameHere(now); // (the last of what a hello brings)
        } else if constexpr (std::is_same_v<T, GameOver>)
          finish(m);
      },
      message);
}

// The game from its start (again, coming back: the stream follows)
void SeatTable::begin(const Start &start) {
  const std::optional<Settings> settings = settingsFromLine(start.settings);
  if (!settings) {
    end_ = End::NotSeated;
    why_ = "the game's settings don't read here";
    return;
  }
  const State whole = newGame(start.players, *settings, start.first);
  if (publicChecksum(whole) != start.checksum)
    ++mismatches_;
  // (another game: its screens have had none of it. The same one, its token
  // can be new: someone joined as its person meanwhile)
  Start last = start_;
  last.token = start.token;
  if (start != last)
    playedTold_ = 0;
  // (no lobby before it: a game under way, joined. Back in one its screens
  // have been in all along, it's here at once, whatever they show; not if its
  // link went before they were)
  if (!started_ && !lobby_)
    comingIn_ = underWay_ = true;
  else if (started_ && !comingIn_ && !screensToCome_)
    send_(Shown{.upTo = 0});
  start_ = start;
  end_ = End::Playing; // (back after the host seemed gone: it's still there)
  why_.clear();
  startView_ = view_ = viewFor(whole, start.you);
  played_.clear();
  stream_.clear();
  onTheWay_.clear();
  turnLog_ = Handheld::TurnLog(
      Handheld::PlayerNames::ofTable(start.players, start.names, people(), you()).cast());
  started_ = true;
  catchingUp_ = false;
  if (pending_)
    moveNotTaken(); // (or made, and in the stream to follow)
}

// A game under way joined, and all of it here: its screens told it as it is
// (none of the moves so far as new), and let in before anything's shown
void SeatTable::gameHere(Clock::time_point now) {
  comingIn_ = false;
  screensToCome_ = settings_.screens;
  playedTold_ = played_.size();
  shownBy(now);
}

void SeatTable::follow(const NumberedMove &move, Clock::time_point now) {
  if (!started_ || catchingUp_ || move.number <= applied())
    return;
  if (move.number != applied() + 1 || !apply(move)) {
    ++mismatches_;
    return askToCatchUp();
  }
  shownBy(now);
}

void SeatTable::replay(const MovesLog &log, Clock::time_point now) {
  if (!started_)
    return;
  view_ = startView_;
  played_.clear();
  stream_.clear();
  onTheWay_.clear();
  turnLog_ = Handheld::TurnLog(
      Handheld::PlayerNames::ofTable(start_.players, start_.names, people(), you()).cast());
  catchingUp_ = false;
  for (const NumberedMove &move : log.moves)
    if (move.number != applied() + 1 || !apply(move)) {
      ++mismatches_; // (the host's own stream out of step: nothing more to ask)
      break;
    }
  shownBy(now);
}

// A move applied to the view: false if the view refuses it, or its checksum
// then isn't the host's
bool SeatTable::apply(const NumberedMove &move) {
  const int turn = view_.turn;
  const State before = view_;
  // (what the screens haven't had, told in steps round its last roll:
  // takeSnapshot)
  const auto isRoll = [](const Action &action) { return action.kind == Action::Kind::Roll; };
  if (isRoll(move.action))
    onTheWay_.clear();
  if (!comingIn_ && played_.size() > playedTold_ &&
      (isRoll(move.action) || isRoll(played_.back().action)))
    onTheWay_.push_back(snapshot());
  if (!Game::apply(view_, move.action))
    return false;
  turnLog_.record(before, move.action, view_);
  played_.push_back({turn, move.action});
  stream_.push_back(move);
  if (pending_ && applied() > pending_->after)
    pending_.reset(); // (its move made, or the game moved on without it)
  // (what the screens would get: nothing another player's. Not the deck:
  // a known card in it is one this player put back, when it was empty)
  Handheld::TableSnapshot seen;
  seen.state = view_;
  seen.state.deck.clear();
  seen.viewer = you();
  seen.played = {played_.back()};
  for (const std::string &secret : Handheld::secretsIn(seen, true))
    secrets_.push_back("move " + std::to_string(move.number) + ": " + secret);
  return publicChecksum(view_) == move.checksum;
}

void SeatTable::askToCatchUp() {
  catchingUp_ = true;
  ++catchUps_;
  send_(CatchUp{});
}

void SeatTable::shownBy(Clock::time_point now) {
  showDue_ = now + settings_.showFor;
  advance(now);
}

void SeatTable::advance(Clock::time_point now) {
  if (showDue_ && now >= *showDue_ && linked_ && !held_ && !comingIn_ && !screensToCome_) {
    showDue_.reset();
    send_(Shown{.upTo = applied()});
  }
  const auto hostGoneAfter = started_ ? settings_.hostGoneAfter : settings_.lobbyHostGoneAfter;
  if (lostSince_ && end_ == End::Playing && now - *lostSince_ >= hostGoneAfter) {
    end_ = End::HostLeft;
    why_ = "the host left";
  }
}

void SeatTable::holdShown(bool on, Clock::time_point now) {
  held_ = on;
  if (!on && std::exchange(screensToCome_, false))
    send_(Shown{.upTo = 0}); // (in the game: the host needn't wait for a show)
  advance(now);
}

// The host's whole log, replayed from its start: the same number of moves,
// and the same open state and winner as the view's
void SeatTable::finish(const GameOver &over) {
  fullLog_ = over.log;
  end_ = End::Over;
  const auto log = ActionLog::read<Game>(over.log);
  if (!log) {
    logAgrees_ = false;
    return;
  }
  const ActionLog::Replay<Game> replayed = ActionLog::replay(*log);
  const bool seedKept =
      std::ranges::any_of(log->meta, [](const auto &meta) { return meta.first == "seed"; });
  logAgrees_ = replayed.ok() && !seedKept && replayed.played == applied() &&
               replayed.state.winner == view_.winner &&
               publicChecksum(replayed.state) == publicChecksum(view_);
}

bool SeatTable::canMove() const {
  // (nor while a bot still plays for them)
  const bool botMoves = (status_.botsFor & (1u << you())) != 0;
  return started() && end_ == End::Playing && linked_ && !pending_ && !botMoves && !catchingUp_ &&
         !Game::isOver(view_);
}

bool SeatTable::yourMove() const {
  return canMove() && view_.phase != Phase::RollDraw && Game::currentPlayer(view_) == you();
}

bool SeatTable::yourRollWaits() const {
  return canMove() && view_.phase == Phase::RollDraw && view_.turn == you();
}

std::vector<Action> SeatTable::moves() const {
  return yourMove() ? Handheld::personMovesIn(view_) : std::vector<Action>{};
}

void SeatTable::moveNotTaken() {
  pending_.reset();
  ++notTaken_;
}

bool SeatTable::play(const Action &move) {
  const bool roll = move.kind == Action::Kind::Roll;
  if (roll ? !yourRollWaits() : !yourMove()) {
    if (!pending_)
      moveNotTaken();
    return false;
  }
  pending_ = Intent{.after = applied(), .action = move};
  send_(*pending_);
  return true;
}

bool SeatTable::isPerson(int player) const {
  return player >= 0 && player < kMaxPlayers && (start_.people & (1u << player)) != 0;
}

std::array<bool, kMaxPlayers> SeatTable::people() const {
  std::array<bool, kMaxPlayers> people{};
  for (int p = 0; p < kMaxPlayers; ++p)
    people[static_cast<std::size_t>(p)] = isPerson(p);
  return people;
}

Handheld::TableSnapshot SeatTable::snapshot() const {
  Handheld::TableSnapshot snapshot;
  snapshot.state = view_;
  snapshot.paused = paused();
  snapshot.viewer = you();
  snapshot.yourMove = yourMove();
  snapshot.moves = moves();
  // (your roll, while the host can take it: not while it's on its way)
  snapshot.waitingForDice = yourRollWaits();
  // (a roll waiting is told apart from the last by the moves before it, and
  // from itself asked for and not taken)
  snapshot.diceSeed = view_.phase == Phase::RollDraw && !Game::isOver(view_)
                          ? (std::uint64_t{notTaken_} << 32) + applied() + 1u
                          : 0;
  snapshot.hostRolls = true;
  snapshot.firstRoll = {.first = start_.first, .rounds = {}, .ordersEveryone = true};
  for (const std::vector<std::uint8_t> &round : start_.orderRolls)
    snapshot.firstRoll.rounds.emplace_back(round.begin(), round.end());
  snapshot.underWay = underWay_;
  snapshot.played = played_;
  snapshot.turns = turnLog_.turns();
  snapshot.turnsEnded = turnLog_.ended();
  if (!Game::isOver(view_)) {
    snapshot.waitingFor = static_cast<std::uint8_t>(status_.waitingFor & ~(1u << you()));
    snapshot.botsFor = status_.botsFor;
  }
  snapshot.botAfterSeconds = start_.botAfterSeconds;
  return snapshot;
}

SeatTable::Told SeatTable::toTell() const {
  return {.applied = applied(),
          .notTaken = notTaken_,
          .status = status_,
          .moving = yourMove() || yourRollWaits(),
          .end = end_};
}

// (caught up from the start, not till it has the moves they've had; nor, a
// checksum wrong, the board that was: they'd keep it, put right with nothing
// else changed)
bool SeatTable::screensBehind() const {
  return started() && !catchingUp_ && played_.size() >= playedTold_ && told_ != toTell();
}

Handheld::TableSnapshot SeatTable::takeSnapshot() {
  Handheld::TableSnapshot next;
  if (!onTheWay_.empty()) {
    // (gone on from since: none of it theirs to make)
    next = std::move(onTheWay_.front());
    onTheWay_.erase(onTheWay_.begin());
    next.yourMove = next.waitingForDice = false;
    next.moves.clear();
    next.waitingFor = 0;
    told_.reset(); // (what came after it still to tell)
  } else {
    next = snapshot();
    told_ = toTell();
  }
  const std::size_t had = std::exchange(playedTold_, next.played.size());
  next.played.erase(next.played.begin(), next.played.begin() + static_cast<std::ptrdiff_t>(had));
  return next;
}

} // namespace CosmicHex::NetPlay
