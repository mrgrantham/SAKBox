// Views.hpp - Cosmic Hex as each player may see it, for play between
// devices: the host holds the whole game and sends each player its moves,
// with others' cards unknown; each device follows them on its own view of
// the game, with the same rules (Game::apply), and checks it against the
// host's after every move by a checksum of what's open to everyone.
//
//   State view = viewFor(game, me);                    // at the start, on each device
//   // the host, for each move:
//   const Action seen = redactFor(game, action, player);  // (before applying it)
//   Game::apply(game, action);
//   send(player, seen, publicChecksum(game));
//   // each device:
//   Game::apply(view, seen);
//   if (publicChecksum(view) != checksum) ...           // out of step: catch up from the host
//
// What's hidden is the cards (Charters and the action cards) in each
// player's hand, the two dealt to a player to keep one, and the deck:
// another player's are kUnknownCard in a view. Resources are open
// information, as the rules have it (only the screens hide a stolen card's
// kind from third players). The dealer's seed never leaves the host.
#pragma once

#include <CosmicHex/Rules.hpp>

#include <cstdint>

namespace CosmicHex {

// The game as `player` may know it: the others' cards, those being dealt
// to them, and the deck unknown; everything else as it is. Player -1 is an
// onlooker, who sees no one's cards.
State viewFor(const State &state, int player);

// The action as `player` sees it, from the host's state before it: the
// cards dealt to another player, and the one they keep, unknown. Every
// other action is open to all (a card's id is told when it's played or
// revealed). Applied to the player's view, it keeps the view in step.
Action redactFor(const State &before, const Action &action, int player);
// ...by whose turn it was before it (all it needs of that state): as the
// console's moves keep them (TableGame::Played)
Action redactFor(int turn, const Action &action, int player);

// A checksum of what's open to everyone (no one's cards, only how many
// each holds; the deck's size), written field by field in a fixed order:
// the same for the host's game and every player's view of it. The settings
// aren't in it: they're agreed when the game starts and never change.
std::uint32_t publicChecksum(const State &state);

} // namespace CosmicHex
