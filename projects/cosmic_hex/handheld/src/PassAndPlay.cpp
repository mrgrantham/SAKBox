#include <CosmicHex/Handheld/PassAndPlay.hpp>

namespace CosmicHex::Handheld {

PassAndPlay::PassAndPlay(const std::array<Seat, kMaxPlayers> &seats, int players) {
  for (int seat = players - 1; seat >= 0; --seat)
    if (seats[static_cast<std::size_t>(seat)] == Seat::Person)
      holder_ = seat;
}

int PassAndPlay::passingTo(const TableGame &game) const {
  const int person = game.personToMove();
  // (a person on another device makes their move there: not passed to)
  const bool here =
      person >= 0 && game.settings().seats[static_cast<std::size_t>(person)] == Seat::Person;
  return here && person != holder_ ? person : -1;
}

bool PassAndPlay::take(const TableGame &game) {
  const int person = passingTo(game);
  if (person < 0)
    return false;
  holder_ = person;
  return true;
}

int PassAndPlay::viewer(const TableGame &game) const { return passingTo(game) >= 0 ? -1 : holder_; }

bool PassAndPlay::seesAll(const TableGame &game) const { return holder_ < 0 || game.over(); }

} // namespace CosmicHex::Handheld
