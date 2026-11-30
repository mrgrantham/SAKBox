// ScriptedSeat.hpp - a seat of a networked game played by the scripted
// player (ScriptedPlayer), as a person plays it but with no screens drawn:
// the touch panel (BottomScreen, with its map's places) shown the seat's
// view, and the player's taps and presses on it until they make a move or
// throw the dice. Its moves are the seat's chooser (SeatTablePadd's).
//
//   SeatTablePadd::Chooser chooser = ScriptedSeat::chooser(seed);
//   ...or by hand: ScriptedSeat seat(seed); seat.choose(seatTable);
#pragma once

#include <CosmicHex/Handheld/BoardPicture.hpp>
#include <CosmicHex/Handheld/BottomScreen.hpp>
#include <CosmicHex/Handheld/ScriptedPlayer.hpp>
#include <CosmicHex/NetPlay/SeatTable.hpp>
#include <CosmicHex/NetPlay/TablePadds.hpp>

#include <cstdint>
#include <optional>

namespace CosmicHex::NetPlay {

class ScriptedSeat {
public:
  explicit ScriptedSeat(std::uint64_t seed);
  ScriptedSeat(const ScriptedSeat &) = delete;
  ScriptedSeat &operator=(const ScriptedSeat &) = delete;

  // The person's move, if it's theirs to make: the panel's (Roll when the
  // dice wait for them)
  std::optional<Action> choose(const SeatTable &seat);
  // Moves the player got nowhere with on the panel, the first of the
  // seat's moves made instead: none in a good run
  int stalls() const { return stalls_; }

  // A chooser for a SeatTablePadd, with a scripted seat of its own
  static SeatTablePadd::Chooser chooser(std::uint64_t seed);

private:
  Handheld::ScriptedPlayer player_;
  Handheld::BottomScreen screen_;
  Handheld::BoardPicture map_;
  int stalls_ = 0;
  double seconds_ = 0; // (the panel's clock)
};

} // namespace CosmicHex::NetPlay
