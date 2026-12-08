// TableAnnouncement.cpp - a table announced on the local network, as bytes
// (TableAnnouncement.hpp).
#include <CosmicHex/NetPlay/TableAnnouncement.hpp>

#include <algorithm>
#include <utility>

namespace CosmicHex::NetPlay {

namespace {
// The format, the rules version (4 bytes, little-endian), the people and
// the seats, then the host's name and the code, each its length (a byte)
// and its bytes
constexpr std::size_t kFixed = 7;

bool printable(std::string_view text) {
  return std::ranges::all_of(text, [](char c) {
    const auto byte = static_cast<unsigned char>(c);
    return byte >= 0x20 && byte != 0x7f; // (UTF-8's bytes past ASCII too)
  });
}
// A join code as the bridge makes them: four capitals or digits
bool aCode(std::string_view code) {
  return code.size() == 4 && std::ranges::all_of(code, [](char c) {
           return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
         });
}
} // namespace

std::string encode(const TableAnnouncement &announcement) {
  const std::string_view host = std::string_view(announcement.host).substr(0, kLongestHostName);
  const std::string_view code =
      aCode(announcement.code) ? std::string_view(announcement.code) : std::string_view();
  std::string out;
  out += static_cast<char>(kAnnouncementFormat);
  const auto version = static_cast<std::uint32_t>(announcement.rulesVersion);
  for (int shift = 0; shift < 32; shift += 8)
    out += static_cast<char>((version >> shift) & 0xffu);
  out += static_cast<char>(announcement.people);
  out += static_cast<char>(announcement.players);
  out += static_cast<char>(host.size());
  out += host;
  out += static_cast<char>(code.size());
  out += code;
  return out;
}

std::optional<TableAnnouncement> decodeAnnouncement(std::string_view bytes) {
  if (bytes.size() < kFixed + 2 || static_cast<std::uint8_t>(bytes[0]) != kAnnouncementFormat)
    return std::nullopt;
  TableAnnouncement announcement;
  std::uint32_t version = 0;
  for (std::size_t i = 0; i < 4; ++i)
    version |= static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[1 + i])) << (8 * i);
  announcement.rulesVersion = static_cast<std::int32_t>(version);
  announcement.people = static_cast<std::uint8_t>(bytes[5]);
  announcement.players = static_cast<std::uint8_t>(bytes[6]);
  std::size_t at = kFixed;
  const std::size_t hostSize = static_cast<unsigned char>(bytes[at++]);
  if (hostSize > kLongestHostName || bytes.size() < at + hostSize + 1)
    return std::nullopt;
  announcement.host = std::string(bytes.substr(at, hostSize));
  at += hostSize;
  const std::size_t codeSize = static_cast<unsigned char>(bytes[at++]);
  if (bytes.size() != at + codeSize) // (cut short, or bytes left over)
    return std::nullopt;
  announcement.code = std::string(bytes.substr(at, codeSize));
  // (the counts a table can have: 2 to 4 seats, the host in one of them)
  if (announcement.players < 2 || announcement.players > kMaxPlayers || announcement.people < 1 ||
      announcement.people > announcement.players || !printable(announcement.host) ||
      (codeSize != 0 && !aCode(announcement.code)))
    return std::nullopt;
  return announcement;
}

Handheld::TableNearby tableNearby(const TableAnnouncement &announcement, std::string address,
                                  std::uint16_t port, std::uint32_t id) {
  return {.address = std::move(address),
          .port = port,
          .id = id,
          .host = announcement.host,
          .people = announcement.people,
          .players = announcement.players,
          .sameRules = announcement.rulesVersion == Game::kRulesVersion,
          .code = announcement.code};
}

} // namespace CosmicHex::NetPlay
