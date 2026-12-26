// HostTable.hpp - a networked game of Cosmic Hex as its host plays it: the
// whole game (Handheld::TableGame, the seed, the dealer, the bots), each
// person on a device of their own in a Remote seat. No padds and no
// network: what arrives is handed to it, with the time, and what it sends
// goes out through `send`, to a device by its seat at the bridge
// (HostTablePadd joins it to a BridgePadd).
//
//   HostTable host({.table = {.seed = seed}}, send);
//   host.hello(device, hello, now);              // each device as it takes its seat
//   host.choose({.players = 3, .board = "T4"});  // the host's choices in the lobby
//   host.start(now);                             // the roll orders everyone; bots fill
//   host.intent(device, intent, now);            // a person's move, checked, made or refused
//   host.shown(device, shown, now);              // how far a device's screens have got
//   host.presence(bridge.seats, bridge.quiet, now);  // who's linked
//   host.advance(now);                           // the dealer's draws and the bots' moves
//
// - Before the start, the devices that have said hello wait in the lobby
//   (Lobby), each told it as it changes (LobbyState): who's in, how many
//   will play, the board, and what happens when a device drops out. One
//   more than the table seats is refused ("the game is full"), and so is
//   another rules version. The host closing the table tells everyone in
//   it (close).
// - The host checks every intent: from the seat whose move it is (or whose
//   roll waits), legal, and made after the moves the host has made (else
//   the game has moved on). One that isn't is refused, to that device only,
//   and the device stays seated.
// - Each seat gets every move as it may see it (redactFor), numbered, with
//   the open state's checksum after it (publicChecksum). The seed never
//   leaves the host.
// - The host decides each roll (TableGame::dealDice); the devices are told
//   the result, as a move.
// - Pacing: before the dealer or a bot moves after a move, the host waits
//   for every seat's device to have shown it (Shown), a few seconds at most.
// - A device gone quiet or left pauses the game ("waiting for"), a move made
//   meanwhile kept for when it goes on; back, it catches up from the start
//   (its whole stream). A bot can stand in for it after a while, if the host
//   says so (botTakesOverAfter), until it's back.
// - Its app closed and opened again, it's its person's by the token it was
//   told at the start (Start::token), or by the name of someone who's away,
//   and nobody else's: its seat at the bridge can be another's. A device
//   that's neither is refused, and told whose name would be let in. They're
//   back once it has shown something (Shown): a device linked whose screens
//   never get into the game doesn't stop the others.
// - A person who joins from another device leaves the first, which is told so
//   (NotSeated) as it's next heard, and can't take the seat back by itself.
// - At the end every device gets the whole log, which replays to the result.
#pragma once

#include <CosmicHex/Handheld/TableGame.hpp>
#include <CosmicHex/NetPlay/Lobby.hpp>
#include <CosmicHex/NetPlay/TableWire.hpp>

#include <SeededRandom/Generator.hpp>

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace CosmicHex::NetPlay {

using Clock = std::chrono::steady_clock;

struct HostSettings {
  // The table's bots, seed and play style. Its seats, players, board, who
  // goes first and names are the start's: from who's joined and the
  // lobby's choices, everyone ordered by the roll
  Handheld::TableSettings table;
  // The most a bot's move or roll waits for every device to have shown the
  // last move (the dealer's draws don't wait)
  std::chrono::milliseconds paceCap{3000};
  // A person whose device has gone quiet or left: the game waits for them,
  // and after this long a bot plays for them until they're back (none:
  // the game waits). The lobby's choice, when it chooses a bot, takes its
  // place
  std::optional<std::chrono::milliseconds> botTakesOverAfter;
};

class HostTable {
public:
  using Send = std::function<void(DeviceSeat to, const ToSeat &message)>;
  HostTable(HostSettings settings, Send send);

  // A device taking its seat: in the lobby, or coming back to the game
  // (sent the game from its start and its whole stream). Refused (NotSeated)
  // on another rules version, the lobby full, or once the game's started
  // without it
  void hello(DeviceSeat from, const Hello &hello, Clock::time_point now);
  // The host's choices in the lobby (Lobby::choose), every device in it
  // told: false if nothing changed (or the game's started)
  bool choose(const LobbyChoices &choices);
  // The host closing the table before its game: everyone in the lobby told
  // (NotSeated), and the lobby emptied
  void close();
  // The game: those in the lobby, bots in the other seats, on the lobby's
  // board, everyone ordered by the roll (rollForOrder), seat 0 first. False
  // once started
  bool start(Clock::time_point now);
  // ...of `players`, whatever the lobby chose (those past it told "the
  // game is full"), on the lobby's board if it fits that many
  bool start(int players, Clock::time_point now);

  void intent(DeviceSeat from, const Intent &intent, Clock::time_point now);
  void shown(DeviceSeat from, const Shown &shown, Clock::time_point now);
  void catchUp(DeviceSeat from);
  // The devices linked to the bridge (its seats taken, and those quiet:
  // bit n for device seat n)
  void presence(std::uint32_t taken, std::uint32_t quiet, Clock::time_point now);
  // The dealer's draws and the bots' moves, once the devices have shown
  // the last; a bot standing in for a person gone a while
  void advance(Clock::time_point now);

  // Devices in the lobby, waiting for the start, and the lobby
  int waiting() const { return static_cast<int>(lobby_.people().size()); }
  const Lobby &lobby() const { return lobby_; }
  bool started() const { return game_ != nullptr; }
  const Handheld::TableGame *game() const { return game_.get(); }
  // The moves made so far
  std::uint32_t moves() const;
  bool over() const { return game_ && game_->over(); }
  // Who the game waits for, and whom a bot plays for
  const Status &status() const { return status_; }
  bool paused() const { return status_.waitingFor != 0; }
  // The player a device plays (-1: none)
  int playerOf(DeviceSeat device) const;
  // Intents refused, each why
  const std::vector<std::string> &refusals() const { return refusals_; }

private:
  // A seat: a person's on a device (remote; else a bot's), the device they
  // play on, whether it's said hello since it last linked and shown anything
  // since (its screens in the game), whether it's linked now and since when
  // it's been away, a bot playing for them, how far its screens have shown,
  // its token, and that of the device they were on before it
  struct Person {
    bool remote = false;
    DeviceSeat device = 0; // (0: none, theirs at the bridge given to another)
    bool greeted = false, inGame = false, linked = false, botStandsIn = false;
    std::optional<Clock::time_point> awaySince;
    std::uint32_t shown = 0;
    std::uint64_t token = 0, lastToken = 0;
    bool away() const { return !greeted || !linked; }
  };
  static constexpr const char *kJoinedElsewhere = "you joined from another device";

  Person joinedFrom(DeviceSeat device);
  Person *personAt(int player);
  void gone(Person &person);
  // Whose device says hello in the game (-1: nobody's), and why it has no seat
  int playerBack(DeviceSeat from, const Hello &hello) const;
  bool joinedElsewhere(const Hello &hello) const;
  std::string whyNotSeated(const Hello &hello) const;
  std::uint64_t newToken();
  std::int32_t botAfterSeconds() const;
  // The newest move, to each device as its player may see it
  void announce(Clock::time_point now);
  void sendGame(int player);
  void sendLobby();
  GameOver gameOver() const; // (the whole log, the seed left out)
  void sendStatus();
  void updateStatus(Clock::time_point now);
  bool everyoneShown(Clock::time_point now) const;
  void refuse(DeviceSeat to, const Intent &intent, std::string why);

  HostSettings settings_;
  Send send_;
  Lobby lobby_;
  std::unique_ptr<Handheld::TableGame> game_;
  Start start_;                          // (each device's, but for `you` and its token)
  std::vector<Person> people_;           // (by player)
  std::vector<std::uint32_t> checksums_; // (after each move)
  Status status_;
  // The move of the person whose turn it is, made while the game waits for
  // someone else
  struct Kept {
    int player = -1;
    Intent intent;
  };
  std::optional<Kept> kept_;
  Clock::time_point lastMove_{};
  bool overSent_ = false;
  std::vector<std::string> refusals_;
  SeededRandom::Generator tokens_;
};

} // namespace CosmicHex::NetPlay
