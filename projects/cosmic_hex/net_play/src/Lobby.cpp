// Lobby.cpp - a networked table as it fills, at its host (Lobby.hpp).
#include <CosmicHex/NetPlay/Lobby.hpp>

#include <CosmicHex/Handheld/PlayerNames.hpp>

#include <algorithm>
#include <utility>

namespace CosmicHex::NetPlay {

using Handheld::PlayerNames;

Lobby::Lobby() : boards_(boardChoices(players_)) {}

std::string Lobby::uniqueName(DeviceSeat device, std::string_view name) const {
  const auto taken = [&](std::string_view candidate) {
    return std::ranges::any_of(people_, [&](const Joined &joined) {
      return joined.device != device && PlayerNames::sameName(joined.name, candidate);
    });
  };
  // (no name: by place, as the seats' colours change with the roll)
  const std::string given =
      name.empty() ? "Player " + std::to_string(people_.size() + 1) : std::string(name);
  std::string unique = given;
  for (int n = 2; taken(unique); ++n)
    unique = given + " " + std::to_string(n);
  return unique;
}

bool Lobby::isNameOf(std::string_view name, std::string_view seated) {
  if (seated.size() <= name.size())
    return PlayerNames::sameName(name, seated);
  // ("Ada 2": uniqueName's)
  const std::string_view apart = seated.substr(name.size());
  return !name.empty() && PlayerNames::sameName(name, seated.substr(0, name.size())) &&
         apart.size() == 2 && apart[0] == ' ' && apart[1] >= '2' && apart[1] <= '9';
}

std::optional<std::string> Lobby::join(DeviceSeat device, std::string_view name) {
  const auto known = std::ranges::find(people_, device, &Joined::device);
  if (known != people_.end()) {
    known->name = uniqueName(device, name);
    return std::nullopt;
  }
  if (static_cast<int>(people_.size()) >= players_)
    return "the game is full";
  Joined joined{.device = device, .name = uniqueName(device, name)};
  // (the host's own person first, whenever its hello comes)
  if (device == kHostDevice)
    people_.insert(people_.begin(), std::move(joined));
  else
    people_.push_back(std::move(joined));
  return std::nullopt;
}

bool Lobby::leave(DeviceSeat device) {
  return std::erase_if(people_, [&](const Joined &joined) { return joined.device == device; }) > 0;
}

bool Lobby::choose(const LobbyChoices &choices) {
  const int before = players_;
  const std::string boardBefore = board().name;
  const int botAfterBefore = botAfter_;
  const int fewest = std::max(2, static_cast<int>(people_.size()));
  if (choices.players >= fewest && choices.players <= kMaxPlayers && choices.players != players_) {
    players_ = choices.players;
    boards_ = boardChoices(players_);
    board_ = 0;
  }
  // (the board asked for, if it's one for this many; else as it was, or
  // the first for a new count)
  const auto asked = std::ranges::find(boards_, choices.board, &NamedBoard::name);
  if (asked != boards_.end())
    board_ = static_cast<std::size_t>(asked - boards_.begin());
  if (std::ranges::contains(Handheld::kBotAfterChoices, choices.botAfterSeconds))
    botAfter_ = choices.botAfterSeconds;
  return players_ != before || board().name != boardBefore || botAfter_ != botAfterBefore;
}

std::optional<std::chrono::milliseconds> Lobby::botTakesOverAfter() const {
  if (botAfter_ <= 0)
    return std::nullopt;
  return std::chrono::seconds(botAfter_);
}

Handheld::TableLobby Lobby::viewFor(DeviceSeat device) const {
  Handheld::TableLobby view{.players = players_,
                            .board = board().name,
                            .botAfterSeconds = botAfter_,
                            .people = {},
                            .you = -1};
  for (const Joined &joined : people_) {
    if (joined.device == device)
      view.you = static_cast<int>(view.people.size());
    view.people.push_back(joined.name);
  }
  return view;
}

} // namespace CosmicHex::NetPlay
