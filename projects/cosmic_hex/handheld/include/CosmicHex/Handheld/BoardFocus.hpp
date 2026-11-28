// BoardFocus.hpp - the D-pad on the board (the user's: every board action
// by the buttons as well as by touch): the places you can choose on the
// board now (your ships that can move; while placing, where it can go, or
// the blockade's planets) and the board's buttons, each where the touch
// panel draws it, and the pointer stepping between them, the nearest the
// way pressed (ScratchPadd::Buttons::nearestToward, as the choosing screens'
// buttons step). BottomScreen keeps the pointer and makes the targets; A
// there does what a touch there does.
//
//   const auto targets = screen.boardTargets();
//   if (const auto next = BoardFocus::step(targets, from, Direction::Right)) ...
//   // the scripted player, buttons only: the first press of the fewest
//   // that reach a target
//   const auto way = BoardFocus::towards(targets, from, goal);
#pragma once

#include <CosmicHex/Handheld/BoardButtons.hpp>
#include <CosmicHex/Rules.hpp>

#include <HexGrid/Layout.hpp>
#include <ScratchPadd/Buttons/Buttons.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace CosmicHex::Handheld::BoardFocus {

using Direction = ScratchPadd::Buttons::Direction;

// A place on the board, or a button over it, that the pointer can be on
struct Target {
  enum class Kind : std::uint8_t { Place, Button };
  Kind kind = Kind::Place;
  Corner place{}; // (a corner; a planet's middle is its corner -1, the blockade's)
  BoardButtons::Button button{};
  HexGrid::Point at{}; // (where it's drawn on the touch panel, in pixels)
  // The same place or button, wherever it's drawn now
  bool same(const Target &other) const {
    return kind == other.kind &&
           (kind == Kind::Place ? place == other.place : button == other.button);
  }
};

// Where the pointer goes from `from` when `direction` is pressed (an
// index into `targets`): none when nothing is that way
std::optional<std::size_t> step(const std::vector<Target> &targets, HexGrid::Point from,
                                Direction direction);

// The first press of the fewest that take the pointer from `from` to
// targets[goal], each press a step(); none when it can't get there (or
// it's there already)
std::optional<Direction> towards(const std::vector<Target> &targets, HexGrid::Point from,
                                 std::size_t goal);

} // namespace CosmicHex::Handheld::BoardFocus
