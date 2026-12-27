// SeatTable.hpp - a networked game of Cosmic Hex as one seat's device
// follows it: the game as that player may see it (a view: viewFor), kept in
// step by the host's moves, each numbered and as they may see it, with the
// open state's checksum after it, which the view's must match. No padds and
// no network: what arrives is handed to it, with the time, and what it sends
// goes up to the host through `send` (SeatTablePadd joins it to a
// BridgePadd). The host's own person follows the game the same way.
//
//   SeatTable seat({.name = "Vega"}, send);
//   seat.linked(true, now);                  // seated at the bridge: its hello
//   seat.receive(message, now);              // the lobby, the start, each move, ...
//   if (seat.yourMove()) seat.play(move);    // an intent, up to the host
//   if (seat.yourRollWaits()) seat.play({Action::Kind::Roll});
//   seat.advance(now);                       // its "shown", the host's absence timed
//
// - It never makes a move itself: its person's intent goes up, and the move
//   comes back from the host as any other does (or is refused).
// - A move missed, or a checksum that doesn't match its view's, has it ask
//   for its whole stream again (CatchUp), and it replays it from the start.
// - Its screens have shown a move `showFor` after it came (none: headless,
//   at once): it says so (Shown), so the host's bots wait for it.
// - Its link to the host gone for `hostGoneAfter`: the game's over for it
//   (the host left), its stream kept; unless the link comes back and the
//   host sends it the game again. In the lobby, with no game to lose, after
//   `lobbyHostGoneAfter`, or at once when the host says it closed the table.
// - Its screens holding the game (a show playing: holdShown), its "shown"
//   waits until they let it go.
// - Joining a game under way (its app closed and opened again, say), its
//   screens are told the game as it is, once it's all here, and none of the
//   moves before as new; and it says nothing's shown till they're in the
//   game, which is when the host counts its person back.
// - At the end it replays the host's whole log, every card in it, and checks
//   it comes to the same result as its view.
#pragma once

#include <CosmicHex/Handheld/TableGame.hpp>
#include <CosmicHex/Handheld/TableSnapshot.hpp>
#include <CosmicHex/Handheld/TurnLog.hpp>
#include <CosmicHex/NetPlay/TableWire.hpp>
#include <CosmicHex/Rules.hpp>

#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace CosmicHex::NetPlay {

using Clock = std::chrono::steady_clock;

struct SeatSettings {
  std::string name; // (its person's)
  std::int32_t rulesVersion = Game::kRulesVersion;
  // How long its screens take to show a move before it says so (headless: none)
  std::chrono::milliseconds showFor{0};
  // Whether it has screens, which let the game go (holdShown) once they're in
  // it: joining a game under way, it says nothing's shown till they have
  bool screens = false;
  // What it kept of a game it was in (Start::token; none: 0), said in its hello
  std::uint64_t token = 0;
  // Its link to the host gone this long: the game's over for it (in the
  // lobby: the bridge's quiet time)
  std::chrono::milliseconds hostGoneAfter{30000};
  std::chrono::milliseconds lobbyHostGoneAfter{6000};
};

class SeatTable {
public:
  using Send = std::function<void(const ToHost &message)>;
  SeatTable(SeatSettings settings, Send send);

  // Seated at the bridge, or not (its link to the host lost): seated again,
  // it says hello, and the host sends it the game so far
  void linked(bool seated, Clock::time_point now);
  void receive(const ToSeat &message, Clock::time_point now);
  // Its "shown" when it's due; the host's absence timed
  void advance(Clock::time_point now);
  // Its screens holding the game for a show (on), or letting it go: its
  // "shown" waits meanwhile
  void holdShown(bool on, Clock::time_point now);
  // Its person's move (Action::Kind::Roll when its roll waits), up to the
  // host, which keeps it while the game waits for someone else: false if it
  // isn't theirs to make now, or one is on its way
  bool play(const Action &move);

  enum class End : std::uint8_t { Playing, Over, HostLeft, NotSeated };
  End end() const { return end_; }
  const std::string &why() const { return why_; } // (NotSeated: the host's reason)
  // The game started, and here (joining one under way: all of it so far)
  bool started() const { return started_ && !comingIn_; }
  // The lobby as the host last sent it (none: nothing yet)
  const std::optional<Handheld::TableLobby> &lobby() const { return lobby_; }
  const Start &start() const { return start_; }
  int you() const { return start_.you; }
  // Whether a seat is a person's (Start::people), and every seat's name and
  // which are people's, for the screens (PlayerNames::ofTable)
  bool isPerson(int player) const;
  std::array<bool, kMaxPlayers> people() const;
  // The game as its player may see it, after the moves applied
  const State &view() const { return view_; }
  std::uint32_t applied() const { return static_cast<std::uint32_t>(stream_.size()); }
  // Each move as it was made (by whose turn it was), and as it came
  const std::vector<Handheld::TableGame::Played> &played() const { return played_; }
  const std::vector<NumberedMove> &stream() const { return stream_; }
  const Status &status() const { return status_; }
  bool paused() const { return status_.waitingFor != 0; }

  // Whether its person may move now (nothing on its way, nor the game
  // catching up; though it waits for someone else: a move is kept till it
  // goes on), and their moves; whether their roll waits
  bool yourMove() const;
  bool yourRollWaits() const;
  std::vector<Action> moves() const;
  // The game as the screens get it (TableSnapshot), for its person: the
  // roll that ordered everyone as the first roll's show, and the dice the
  // host's to throw (TableSnapshot::hostRolls)
  Handheld::TableSnapshot snapshot() const;
  // Whether there's something to tell the screens since the snapshot they
  // last took: a move, their person's turn come or gone, whom the game waits
  // for, its end; and the game as it is, with the moves made since. With a roll
  // among those and others (its link gone a while, say), it's as it was before
  // the last roll first, then with that roll, and the screens are behind still:
  // they show a roll's number before anything tells it, so it's to come by itself
  bool screensBehind() const;
  Handheld::TableSnapshot takeSnapshot();

  // Its checks: moves whose checksum didn't match its view's (or that its
  // view refused), the times it caught up, anything it was sent that its
  // player mayn't see (secretsIn), and its intents refused
  int mismatches() const { return mismatches_; }
  int catchUps() const { return catchUps_; }
  const std::vector<std::string> &secrets() const { return secrets_; }
  const std::vector<Refused> &refusals() const { return refusals_; }
  // At the end: the host's whole log, and whether it replays to the same
  // result as its view (none until it's come)
  const std::string &fullLog() const { return fullLog_; }
  std::optional<bool> logAgrees() const { return logAgrees_; }

private:
  bool canMove() const;
  void begin(const Start &start);
  void gameHere(Clock::time_point now);
  void follow(const NumberedMove &move, Clock::time_point now);
  void replay(const MovesLog &log, Clock::time_point now);
  bool apply(const NumberedMove &move);
  void askToCatchUp();
  void finish(const GameOver &over);
  void shownBy(Clock::time_point now);

  SeatSettings settings_;
  Send send_;
  End end_ = End::Playing;
  std::string why_;
  bool started_ = false, linked_ = false, catchingUp_ = false, held_ = false;
  // Joining a game under way: the game so far still to come, whether it was
  // one, and its screens not in it yet (they've still to let it go)
  bool comingIn_ = false, underWay_ = false, screensToCome_ = false;
  std::optional<Handheld::TableLobby> lobby_;
  Start start_;
  State startView_, view_;
  std::vector<Handheld::TableGame::Played> played_;
  std::vector<NumberedMove> stream_;
  Status status_;
  std::optional<Intent> pending_;
  std::optional<Clock::time_point> showDue_, lostSince_;
  int mismatches_ = 0, catchUps_ = 0;
  std::vector<std::string> secrets_;
  std::vector<Refused> refusals_;
  Handheld::TurnLog turnLog_; // (each turn in a line, for the screens)
  std::string fullLog_;
  std::optional<bool> logAgrees_;
  // What the screens were last told, and how many moves they've had
  struct Told {
    std::uint32_t applied = 0, notTaken = 0;
    Status status;
    bool moving = false;
    End end = End::Playing;
    bool operator==(const Told &) const = default;
  };
  Told toTell() const;
  // Its person's move that won't be made: refused, lost with the link, or
  // never sent. A roll is to be asked for again
  void moveNotTaken();
  std::uint32_t notTaken_ = 0; // (how many weren't)
  std::optional<Told> told_;
  std::size_t playedTold_ = 0;
  // The game as it was on the way to now, if they've still to have it: before
  // the last roll, and with it
  std::vector<Handheld::TableSnapshot> onTheWay_;
};

} // namespace CosmicHex::NetPlay
