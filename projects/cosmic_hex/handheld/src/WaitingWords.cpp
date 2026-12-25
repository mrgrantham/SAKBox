#include <CosmicHex/Handheld/WaitingWords.hpp>

#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Rules.hpp>

#include <cstddef>

namespace CosmicHex::Handheld {

std::vector<int> playersIn(std::uint8_t bits) {
  std::vector<int> players;
  for (int p = 0; p < kMaxPlayers; ++p)
    if ((bits & (1u << p)) != 0)
      players.push_back(p);
  return players;
}

WaitingWords waitingWords(std::uint8_t waitingFor, int botAfterSeconds, const PlayerNames &names) {
  static constexpr ScratchPadd::Scene::Colour kNoOnes{140, 146, 158}; // (PAUSED's grey)
  const std::vector<int> players = playersIn(waitingFor);
  if (players.empty())
    return {};
  if (players.size() == 1) {
    // (the time as the lobby's choice says it: dropOutWords)
    const std::string after = botAfterSeconds % 60 == 0
                                  ? std::to_string(botAfterSeconds / 60) + " min"
                                  : std::to_string(botAfterSeconds) + " s";
    return {.title = "WAITING FOR " + names.upperOf(players.front()),
            .note = botAfterSeconds > 0 ? "a bot plays for them after " + after
                                        : "the game goes on once they're back",
            .colour = BoardColours::ofPlayer(players.front())};
  }
  std::string who = names[players.front()];
  for (std::size_t i = 1; i < players.size(); ++i)
    who += (i + 1 == players.size() ? " and " : ", ") + names[players[i]];
  return {.title = "WAITING FOR " + std::to_string(players.size()) + " PLAYERS",
          .note = who,
          .colour = kNoOnes};
}

} // namespace CosmicHex::Handheld
