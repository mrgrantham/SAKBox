// TableWire.cpp - a networked game's messages as bytes (TableWire.hpp).
#include <CosmicHex/NetPlay/TableWire.hpp>

#include <algorithm>
#include <cstddef>
#include <utility>

namespace CosmicHex::NetPlay {

namespace {

// Writing: numbers little-endian, a string as its length (2 bytes) then it
void put8(std::string &out, std::uint8_t value) { out += static_cast<char>(value); }
void put32(std::string &out, std::uint32_t value) {
  for (int shift = 0; shift < 32; shift += 8)
    out += static_cast<char>((value >> shift) & 0xffu);
}
void put64(std::string &out, std::uint64_t value) {
  put32(out, static_cast<std::uint32_t>(value));
  put32(out, static_cast<std::uint32_t>(value >> 32));
}
void putText(std::string &out, std::string_view text) {
  const auto length = static_cast<std::uint16_t>(std::min<std::size_t>(text.size(), 0xffffu));
  out += static_cast<char>(length & 0xffu);
  out += static_cast<char>(length >> 8);
  out.append(text.substr(0, length));
}

// Reading, from the front: each read fails (and every one after it) when
// the bytes run out; whole() also needs none left over
class Reader {
public:
  explicit Reader(std::string_view bytes) : bytes_(bytes) {}
  std::uint8_t get8() {
    if (!have(1))
      return 0;
    const auto value = static_cast<std::uint8_t>(bytes_[0]);
    bytes_.remove_prefix(1);
    return value;
  }
  std::uint32_t get32() {
    if (!have(4))
      return 0;
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < 4; ++i)
      value |= static_cast<std::uint32_t>(static_cast<unsigned char>(bytes_[i])) << (8 * i);
    bytes_.remove_prefix(4);
    return value;
  }
  std::uint64_t get64() {
    const std::uint64_t low = get32();
    return low | static_cast<std::uint64_t>(get32()) << 32;
  }
  std::string_view take(std::size_t count) {
    if (!have(count))
      return {};
    const std::string_view taken = bytes_.substr(0, count);
    bytes_.remove_prefix(count);
    return taken;
  }
  std::string getText() {
    const std::size_t length = get8() | (static_cast<std::size_t>(get8()) << 8);
    return std::string(take(length));
  }
  std::optional<Action> getAction() {
    const std::optional<Action> action = decodeAction(take(kActionBytes));
    ok_ = ok_ && action.has_value();
    return action;
  }
  std::optional<NumberedMove> getMove() {
    const std::optional<NumberedMove> move = decodeMove(take(kNumberedMoveBytes));
    ok_ = ok_ && move.has_value();
    return move;
  }
  bool ok() const { return ok_; }
  bool more() const { return ok_ && !bytes_.empty(); }
  bool whole() const { return ok_ && bytes_.empty(); }

private:
  bool have(std::size_t count) {
    ok_ = ok_ && bytes_.size() >= count;
    return ok_;
  }
  std::string_view bytes_;
  bool ok_ = true;
};

template <typename T> std::optional<T> ifWhole(const Reader &reader, T value) {
  return reader.whole() ? std::optional<T>(std::move(value)) : std::nullopt;
}

} // namespace

std::string encode(const Hello &message) {
  std::string out;
  put32(out, static_cast<std::uint32_t>(message.rulesVersion));
  putText(out, message.name);
  if (message.token != 0)
    put64(out, message.token);
  return out;
}
template <> std::optional<Hello> decode<Hello>(std::string_view bytes) {
  Reader in(bytes);
  Hello hello{.rulesVersion = static_cast<std::int32_t>(in.get32()), .name = {}};
  hello.name = in.getText();
  if (in.more())
    hello.token = in.get64();
  return ifWhole(in, std::move(hello));
}

std::string encode(const Intent &message) {
  std::string out;
  put32(out, message.after);
  out += encodeAction(message.action);
  return out;
}
template <> std::optional<Intent> decode<Intent>(std::string_view bytes) {
  Reader in(bytes);
  const std::uint32_t after = in.get32();
  const std::optional<Action> action = in.getAction();
  return action ? ifWhole(in, Intent{.after = after, .action = *action}) : std::nullopt;
}

std::string encode(const Shown &message) {
  std::string out;
  put32(out, message.upTo);
  return out;
}
template <> std::optional<Shown> decode<Shown>(std::string_view bytes) {
  Reader in(bytes);
  const Shown shown{.upTo = in.get32()};
  return ifWhole(in, shown);
}

std::string encode(const CatchUp &) { return {}; }
template <> std::optional<CatchUp> decode<CatchUp>(std::string_view bytes) {
  return bytes.empty() ? std::optional<CatchUp>(CatchUp{}) : std::nullopt;
}

// (`you` as a byte, none as 255)
std::string encode(const LobbyState &message) {
  std::string out;
  put8(out, static_cast<std::uint8_t>(message.players));
  putText(out, message.board);
  put32(out, static_cast<std::uint32_t>(message.botAfterSeconds));
  put8(out, static_cast<std::uint8_t>(message.people.size()));
  for (const std::string &name : message.people)
    putText(out, name);
  put8(out, message.you < 0 ? 0xffu : static_cast<std::uint8_t>(message.you));
  return out;
}
template <> std::optional<LobbyState> decode<LobbyState>(std::string_view bytes) {
  Reader in(bytes);
  LobbyState lobby;
  lobby.players = in.get8();
  lobby.board = in.getText();
  lobby.botAfterSeconds = static_cast<std::int32_t>(in.get32());
  const std::uint8_t people = in.get8();
  for (std::uint8_t p = 0; p < people && in.ok(); ++p)
    lobby.people.push_back(in.getText());
  const std::uint8_t you = in.get8();
  lobby.you = you == 0xffu ? -1 : you;
  return ifWhole(in, std::move(lobby));
}

std::string encode(const Start &message) {
  std::string out;
  put8(out, message.you);
  put8(out, message.players);
  put8(out, message.first);
  putText(out, message.settings);
  for (const std::string &name : message.names)
    putText(out, name);
  put8(out, message.people);
  put8(out, static_cast<std::uint8_t>(message.orderRolls.size()));
  for (const std::vector<std::uint8_t> &round : message.orderRolls) {
    put8(out, static_cast<std::uint8_t>(round.size()));
    for (const std::uint8_t face : round)
      put8(out, face);
  }
  put32(out, message.checksum);
  put32(out, static_cast<std::uint32_t>(message.botAfterSeconds));
  put64(out, message.token);
  return out;
}
template <> std::optional<Start> decode<Start>(std::string_view bytes) {
  Reader in(bytes);
  Start start;
  start.you = in.get8();
  start.players = in.get8();
  start.first = in.get8();
  start.settings = in.getText();
  for (std::string &name : start.names)
    name = in.getText();
  start.people = in.get8();
  const std::uint8_t rounds = in.get8();
  for (std::uint8_t r = 0; r < rounds && in.ok(); ++r) {
    std::vector<std::uint8_t> &round = start.orderRolls.emplace_back(in.get8());
    for (std::uint8_t &face : round)
      face = in.get8();
  }
  start.checksum = in.get32();
  start.botAfterSeconds = static_cast<std::int32_t>(in.get32());
  start.token = in.get64();
  return ifWhole(in, std::move(start));
}

std::string encode(const Move &message) { return encodeMove(message); }
template <> std::optional<Move> decode<Move>(std::string_view bytes) { return decodeMove(bytes); }

std::string encode(const Refused &message) {
  std::string out;
  put32(out, message.after);
  out += encodeAction(message.action);
  putText(out, message.why);
  return out;
}
template <> std::optional<Refused> decode<Refused>(std::string_view bytes) {
  Reader in(bytes);
  const std::uint32_t after = in.get32();
  const std::optional<Action> action = in.getAction();
  std::string why = in.getText();
  return action ? ifWhole(in, Refused{.after = after, .action = *action, .why = std::move(why)})
                : std::nullopt;
}

std::string encode(const NotSeated &message) {
  std::string out;
  putText(out, message.why);
  return out;
}
template <> std::optional<NotSeated> decode<NotSeated>(std::string_view bytes) {
  Reader in(bytes);
  NotSeated notSeated{.why = in.getText()};
  return ifWhole(in, std::move(notSeated));
}

std::string encode(const MovesLog &message) {
  std::string out;
  out.reserve(4 + message.moves.size() * kNumberedMoveBytes);
  put32(out, static_cast<std::uint32_t>(message.moves.size()));
  for (const NumberedMove &move : message.moves)
    out += encodeMove(move);
  return out;
}
template <> std::optional<MovesLog> decode<MovesLog>(std::string_view bytes) {
  Reader in(bytes);
  const std::uint32_t count = in.get32();
  if (bytes.size() != 4 + std::size_t{count} * kNumberedMoveBytes)
    return std::nullopt;
  MovesLog log;
  log.moves.reserve(count);
  for (std::uint32_t i = 0; i < count && in.ok(); ++i)
    if (const std::optional<NumberedMove> move = in.getMove())
      log.moves.push_back(*move);
  return ifWhole(in, std::move(log));
}

std::string encode(const Status &message) {
  std::string out;
  put8(out, message.waitingFor);
  put8(out, message.botsFor);
  return out;
}
template <> std::optional<Status> decode<Status>(std::string_view bytes) {
  Reader in(bytes);
  Status status;
  status.waitingFor = in.get8();
  status.botsFor = in.get8();
  return ifWhole(in, status);
}

// (the log's text as it is: it can be longer than a name, so its length is 4 bytes)
std::string encode(const GameOver &message) {
  std::string out;
  put32(out, static_cast<std::uint32_t>(message.log.size()));
  out += message.log;
  return out;
}
template <> std::optional<GameOver> decode<GameOver>(std::string_view bytes) {
  Reader in(bytes);
  const std::uint32_t length = in.get32();
  GameOver over{.log = std::string(in.take(length))};
  return ifWhole(in, std::move(over));
}

} // namespace CosmicHex::NetPlay
