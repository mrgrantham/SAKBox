// TableWire.hpp - what a networked game of Cosmic Hex says between devices,
// and each message as bytes. The host holds the game (HostTable); every
// other device, and the host's own person, follows it on a view
// (SeatTable). Up to the host: a device's hello as it takes its seat, its
// person's moves (intents), how far its screens have shown, and a request
// to catch up. Down to each seat, through the bridge's To<T>: the lobby as
// it fills, the game as it starts, each move as that seat may see it (numbered, with the open
// state's checksum), a move refused, the whole stream again to catch up,
// who the game waits for, and the whole log at the end.
//
//   const std::string bytes = encode(Intent{.after = 12, .action = move});
//   const std::optional<Intent> back = decode<Intent>(bytes);   // nothing if it isn't one
//
// Each field is written on its own (MoveCodec's bytes for actions, 32-bit
// numbers little-endian, a string as its length and its bytes), so every
// device reads the same whatever its padding or the size of its int. The
// rules version is checked once, in the hello (versionMismatch); a change
// to these bytes is a new rules version, as a change to an action's is.
#pragma once

#include <CosmicHex/Handheld/TableLobby.hpp>
#include <CosmicHex/MoveCodec.hpp>
#include <CosmicHex/Rules.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace CosmicHex::NetPlay {

// A device's seat at the bridge (ScratchPadd::Network::Seat: the host is 1)
using DeviceSeat = std::uint8_t;
inline constexpr DeviceSeat kHostDevice = 1;

// ---------------------------------------------------------------------------
// Up to the host

// A device taking its seat (and again whenever it comes back): its rules
// version, its person's name, and the token its Start had, if it's been in a
// game here (Start::token; none: 0). With none, its bytes are the first
// version's, so a host on that reads it and can say why it's refused
struct Hello {
  std::int32_t rulesVersion = Game::kRulesVersion;
  std::string name;
  std::uint64_t token = 0;
  bool operator==(const Hello &) const = default;
};
// A move its person would make, after the first `after` moves of the game
// (a roll's is Action::Kind::Roll: the host throws the dice)
struct Intent {
  std::uint32_t after = 0;
  Action action;
  bool operator==(const Intent &) const = default;
};
// Its screens have shown the game up to this move (the host's bots wait
// for every seat's, a few seconds at most)
struct Shown {
  std::uint32_t upTo = 0;
  bool operator==(const Shown &) const = default;
};
// Its view is out of step (or it missed moves): the whole stream again
struct CatchUp {
  bool operator==(const CatchUp &) const = default;
};

// ---------------------------------------------------------------------------
// Down to each seat

// The table as it fills, before the start, as this device sees it (its
// place among the people): sent to every device in the lobby whenever
// anything in it changes, someone joining or leaving or the host choosing
using LobbyState = Handheld::TableLobby;

// The game as it starts, for one seat: which player it is, the agreed
// settings (settingsLine), the players' names in their order (the roll's:
// seat 0 first), whose seats are people's (bit p; the rest bots') and the
// roll's dice by seat, each round (0: not rolling), and the open state's
// checksum, to check the start it builds. How long the game waits for someone
// away before a bot plays for them (0: until they're back). And this device's
// token, a random number told to no other: said in its hello, the seat is its
// own, whatever its name and wherever the bridge seats it
struct Start {
  std::uint8_t you = 0;
  std::uint8_t players = 0;
  std::uint8_t first = 0;
  std::string settings;
  std::array<std::string, kMaxPlayers> names{};
  std::uint8_t people = 0;
  std::vector<std::vector<std::uint8_t>> orderRolls;
  std::uint32_t checksum = 0;
  std::int32_t botAfterSeconds = 0;
  std::uint64_t token = 0;
  bool operator==(const Start &) const = default;
};
// One move, as the seat may see it (NumberedMove: redactFor, then
// publicChecksum after it)
using Move = NumberedMove;
// An intent the host won't make, and why ("not your move", "the game has
// moved on"): the device stays seated
struct Refused {
  std::uint32_t after = 0;
  Action action;
  std::string why;
  bool operator==(const Refused &) const = default;
};
// The host won't seat this device, and why (another version of Cosmic Hex,
// the game started without it, or its person joined from another device)
struct NotSeated {
  std::string why;
  bool operator==(const NotSeated &) const = default;
};
// The seat's whole stream from the first move, to catch up from
struct MovesLog {
  std::vector<NumberedMove> moves;
  bool operator==(const MovesLog &) const = default;
};
// Who the game waits for (players whose devices have gone quiet or left),
// and whom a bot plays for meanwhile; bit n for player n
struct Status {
  std::uint8_t waitingFor = 0;
  std::uint8_t botsFor = 0;
  bool operator==(const Status &) const = default;
};
// The game over: its whole action log (ActionLog's text, every card in it,
// the seed left out), which replays to the same result
struct GameOver {
  std::string log;
  bool operator==(const GameOver &) const = default;
};

using ToHost = std::variant<Hello, Intent, Shown, CatchUp>;
using ToSeat =
    std::variant<LobbyState, Start, Move, Refused, NotSeated, MovesLog, Status, GameOver>;

// ---------------------------------------------------------------------------
// As bytes

std::string encode(const Hello &message);
std::string encode(const Intent &message);
std::string encode(const Shown &message);
std::string encode(const CatchUp &message);
std::string encode(const LobbyState &message);
std::string encode(const Start &message);
std::string encode(const Move &message);
std::string encode(const Refused &message);
std::string encode(const NotSeated &message);
std::string encode(const MovesLog &message);
std::string encode(const Status &message);
std::string encode(const GameOver &message);

// Nothing if the bytes aren't one (too short, too long, an action that
// isn't one)
template <typename T> std::optional<T> decode(std::string_view bytes);
template <> std::optional<Hello> decode<Hello>(std::string_view bytes);
template <> std::optional<Intent> decode<Intent>(std::string_view bytes);
template <> std::optional<Shown> decode<Shown>(std::string_view bytes);
template <> std::optional<CatchUp> decode<CatchUp>(std::string_view bytes);
template <> std::optional<LobbyState> decode<LobbyState>(std::string_view bytes);
template <> std::optional<Start> decode<Start>(std::string_view bytes);
template <> std::optional<Move> decode<Move>(std::string_view bytes);
template <> std::optional<Refused> decode<Refused>(std::string_view bytes);
template <> std::optional<NotSeated> decode<NotSeated>(std::string_view bytes);
template <> std::optional<MovesLog> decode<MovesLog>(std::string_view bytes);
template <> std::optional<Status> decode<Status>(std::string_view bytes);
template <> std::optional<GameOver> decode<GameOver>(std::string_view bytes);

// Each message's name on the bridge (short: it goes with every frame)
template <typename T> constexpr std::string_view wireName();
template <> constexpr std::string_view wireName<Hello>() { return "hi"; }
template <> constexpr std::string_view wireName<Intent>() { return "intent"; }
template <> constexpr std::string_view wireName<Shown>() { return "shown"; }
template <> constexpr std::string_view wireName<CatchUp>() { return "catchup"; }
template <> constexpr std::string_view wireName<LobbyState>() { return "lobby"; }
template <> constexpr std::string_view wireName<Start>() { return "start"; }
template <> constexpr std::string_view wireName<Move>() { return "move"; }
template <> constexpr std::string_view wireName<Refused>() { return "refused"; }
template <> constexpr std::string_view wireName<NotSeated>() { return "away"; }
template <> constexpr std::string_view wireName<MovesLog>() { return "log"; }
template <> constexpr std::string_view wireName<Status>() { return "status"; }
template <> constexpr std::string_view wireName<GameOver>() { return "over"; }

} // namespace CosmicHex::NetPlay
