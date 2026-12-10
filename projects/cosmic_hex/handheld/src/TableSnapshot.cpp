#include <CosmicHex/Handheld/TableSnapshot.hpp>

#include <CosmicHex/Describe.hpp>
#include <CosmicHex/Views.hpp>

#include <algorithm>
#include <utility>

namespace CosmicHex::Handheld {

TableSnapshot snapshotOf(const TableGame &game, std::size_t playedFrom, bool paused,
                         std::uint64_t seed, const PassAndPlay &seats) {
  const auto &history = game.history();
  const std::size_t shown = std::min<std::size_t>(history.size(), 8);
  const auto &played = game.played();
  const std::size_t from = std::min(playedFrom, played.size());
  const int viewer = seats.viewer(game), passTo = seats.passingTo(game);
  const bool all = seats.seesAll(game);
  const bool dice = game.waitingForDice(), yours = viewer >= 0 && game.personToMove() == viewer;
  std::vector<CosmicHex::Action> moves;
  std::vector<std::string> moveText;
  if (yours) {
    moves = game.personMoves();
    // (the moves in words to the one making them: "You build a station")
    Cast cast = game.cast();
    cast.you = viewer;
    for (const CosmicHex::Action &move : moves)
      moveText.push_back(CosmicHex::describe(game.state(), move, cast));
  }
  std::vector<TableGame::Played> seen(played.begin() + static_cast<long>(from), played.end());
  if (!all)
    for (TableGame::Played &move : seen)
      move.action = redactFor(move.player, move.action, viewer);
  return TableSnapshot{.state = all ? game.state() : viewFor(game.state(), viewer),
                       .lastMoves = std::vector<std::string>(
                           history.end() - static_cast<long>(shown), history.end()),
                       .lastThinkSeconds = game.lastThinkSeconds(),
                       .paused = paused,
                       .viewer = viewer,
                       .passTo = passTo,
                       .seesAll = all,
                       .yourMove = yours,
                       .moves = std::move(moves),
                       .moveText = std::move(moveText),
                       .waitingForDice = dice,
                       .diceSeed = dice ? seed * 1000003u + game.movesMade() : 0,
                       .firstRoll = game.firstRoll(),
                       .played = std::move(seen),
                       .turns = game.turnLog().turns(),
                       .turnsEnded = game.turnLog().ended(),
                       .botGames = game.lastBotIterations(),
                       .botSearch = game.lastSearch()};
}

std::vector<std::string> secretsIn(const TableSnapshot &snapshot, bool people) {
  std::vector<std::string> found;
  const State &state = snapshot.state;
  if (snapshot.passTo >= 0 && (snapshot.viewer >= 0 || !snapshot.moves.empty()))
    found.push_back("seen while the console is passed to player " +
                    std::to_string(snapshot.passTo + 1));
  if (!people || (snapshot.seesAll && Game::isOver(state)))
    return found;
  if (snapshot.seesAll)
    found.push_back("everything seen before the game's over");
  const auto known = [](const std::vector<int> &cards) {
    return std::ranges::any_of(cards, [](int card) { return card != kUnknownCard; });
  };
  for (int p = 0; p < state.players; ++p)
    if (p != snapshot.viewer && known(state.player[static_cast<std::size_t>(p)].contracts))
      found.push_back("player " + std::to_string(p + 1) + "'s cards");
  if (known(state.deck))
    found.push_back("the deck");
  if (state.turn != snapshot.viewer && std::ranges::any_of(state.offered, [](int card) {
        return card >= 0 && card != kUnknownCard;
      }))
    found.push_back("the cards dealt to player " + std::to_string(state.turn + 1));
  for (const TableGame::Played &move : snapshot.played)
    if (move.player != snapshot.viewer && redactFor(move.player, move.action, -1) != move.action)
      found.push_back("a card dealt to or kept by player " + std::to_string(move.player + 1));
  return found;
}

} // namespace CosmicHex::Handheld
