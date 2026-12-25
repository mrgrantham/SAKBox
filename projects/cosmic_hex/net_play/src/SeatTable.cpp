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
  send_(Hello{.rulesVersion = settings_.rulesVersion, .name = settings_.name});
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
        } else if constexpr (std::is_same_v<T, Status>)
          status_ = m;
        else if constexpr (std::is_same_v<T, GameOver>)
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
  if (start != start_)
    playedTold_ = 0; // (another game: its screens have had none of it)
  start_ = start;
  end_ = End::Playing; // (back after the host seemed gone: it's still there)
  why_.clear();
  startView_ = view_ = viewFor(whole, start.you);
  played_.clear();
  stream_.clear();
  turnLog_ = Handheld::TurnLog(
      Handheld::PlayerNames::ofTable(start.players, start.names, people(), you()).cast());
  started_ = true;
  catchingUp_ = false;
  if (pending_)
    moveNotTaken(); // (or made, and in the stream to follow)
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
  if (showDue_ && now >= *showDue_ && linked_ && !held_) {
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
  return started_ && end_ == End::Playing && linked_ && !pending_ && !paused() && !catchingUp_ &&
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
  // (your roll, while the host can take it: not while it's on its way, nor
  // the game paused)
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
  snapshot.played = played_;
  snapshot.turns = turnLog_.turns();
  snapshot.turnsEnded = turnLog_.ended();
  return snapshot;
}

SeatTable::Told SeatTable::toTell() const {
  return {.applied = applied(),
          .notTaken = notTaken_,
          .status = status_,
          .moving = yourMove() || yourRollWaits(),
          .end = end_};
}

// (caught up from the start, not till it has the moves they've had)
bool SeatTable::screensBehind() const {
  return started_ && played_.size() >= playedTold_ && told_ != toTell();
}

Handheld::TableSnapshot SeatTable::takeSnapshot() {
  told_ = toTell();
  Handheld::TableSnapshot now = snapshot();
  now.played.erase(now.played.begin(),
                   now.played.begin() + static_cast<std::ptrdiff_t>(playedTold_));
  playedTold_ = played_.size();
  return now;
}

} // namespace CosmicHex::NetPlay
