// PassAndPlay.hpp - one console passed round the people at a table: whose
// eyes the screens are for (the holder's: their cards shown, everyone
// else's hidden, the game as viewFor gives it them), and, when a move
// waits for another person, the console passed to them, the screens
// showing no one's cards ("Pass to Lee") until they take it. Bots' moves
// don't pass it: whoever holds it watches them. With one person it never
// passes; with none (bots watched) and once the game is over, the screens
// see everything, as an onlooker at the table would.
//
//   PassAndPlay seats(settings.seats, settings.players);
//   const TableSnapshot snapshot = snapshotOf(game, from, paused, seed, seats);
//   if (seats.passingTo(game) >= 0) ...   // the curtain, until they take it:
//   seats.take(game);                     // they hold it, their view next
#pragma once

#include <CosmicHex/Handheld/Seating.hpp>
#include <CosmicHex/Handheld/TableGame.hpp>

#include <array>

namespace CosmicHex::Handheld {

class PassAndPlay {
public:
  PassAndPlay() = default; // (bots only: no one holds it)
  // The first person holds it at first (the one who set the game up)
  PassAndPlay(const std::array<Seat, kMaxPlayers> &seats, int players);

  // The person holding the console (-1: no one, bots only)
  int holder() const { return holder_; }
  // The person the game waits for, when they aren't holding it (-1: none)
  int passingTo(const TableGame &game) const;
  // They've taken it: false if no one was waiting for it
  bool take(const TableGame &game);

  // Whose view the screens get now: the holder's, or no one's (-1) while
  // it's passed; and whether they may see everything (no people, or the
  // game over: every card turned over at the end)
  int viewer(const TableGame &game) const;
  bool seesAll(const TableGame &game) const;

private:
  int holder_ = -1;
};

} // namespace CosmicHex::Handheld
