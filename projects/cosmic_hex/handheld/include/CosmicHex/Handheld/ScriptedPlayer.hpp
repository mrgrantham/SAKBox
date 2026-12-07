// ScriptedPlayer.hpp - a person's moves made through the touch panel (each
// person's, when they pass the console round: taking it as it's passed to
// them), as a person makes them: what the bottom screen shows read (its mode, its
// buttons, the places it marks), and a touch or a button chosen from it,
// one at a time. A choice of where is random (by its seed), the rest
// sensible: roll when the dice wait; build what's worth most of what can
// be built, or trade with the bank when that brings the next build closer
// (both as the bots' trading rule reckons: TradingRule); move a ship; else
// end the turn; pick, keep, steal and answer (an offer taken as the bots'
// rule would) when a choosing screen opens. The scripted runs on the Mac
// (ScriptedGame) and the DS's self-playing build (cosmic-hex-ds-scripted)
// both ask it what to do next. Buttons only (scripted_play --buttons,
// cosmic-hex-ds-scripted-buttons), it never taps: the D-pad takes the
// board's pointer to a ship, a marked place or a button
// (BoardFocus::towards) and A chooses it, so every move a game needs is
// made without the stylus. Either way, the trade room is played by the
// D-pad, as the build screen is.
//
//   ScriptedPlayer player(seed);
//   const ScriptedInput input = player.next(snapshot, bottomScreen, map, yourRollWaits);
//   // input.kind: a tap at (input.x, input.y) on the touch panel, or a
//   // press of input.key (BottomScreen's keys: the pad's)
#pragma once

#include <CosmicHex/Handheld/BoardPicture.hpp>
#include <CosmicHex/Handheld/BottomScreen.hpp>
#include <CosmicHex/Handheld/TableSnapshot.hpp>

#include <SeededRandom/Generator.hpp>

#include <cstdint>
#include <optional>

namespace CosmicHex::Handheld {

struct ScriptedInput {
  enum class Kind : std::uint8_t { None, Tap, Press };
  Kind kind = Kind::None;
  int x = 0, y = 0;        // (a tap: where, in the touch panel's pixels)
  BottomScreen::Key key{}; // (a press)
};

class ScriptedPlayer {
public:
  // A trade with the bank: what's given (as many as the rate) for one of
  // what's got
  struct BankDeal {
    int give = 0, get = 0;
  };

  explicit ScriptedPlayer(std::uint64_t seed, bool buttonsOnly = false);

  // What to do next, looking at the game (`snapshot`), the touch panel
  // (`screen`) and the map on it (`map`: where each corner is); nothing
  // while it isn't your move
  ScriptedInput next(const TableSnapshot &snapshot, const BottomScreen &screen,
                     const BoardPicture &map, bool yourRollWaits);

  // How often it got nowhere (the same screen for many inputs: it backed
  // out), or the D-pad couldn't take the pointer where it was going: a
  // run's stalls, none in a good one
  int stalls() const { return stalls_; }

private:
  ScriptedInput onTheBoard(const TableSnapshot &snapshot, const BottomScreen &screen,
                           const BoardPicture &map, bool yourRollWaits);
  ScriptedInput placing(const BottomScreen &screen, const BoardPicture &map);
  ScriptedInput building();
  ScriptedInput trading(const TableSnapshot &snapshot, const BottomScreen &screen);
  bool chance(int percent);
  // A board button pressed: touched, or (buttons only) the pointer taken
  // there and A; none when it isn't there to press
  std::optional<ScriptedInput> use(const BottomScreen &screen, BoardButtons::Button button);
  // A place on the board chosen (a ship, a marked corner, a planet):
  // touched, or the pointer taken there and A
  std::optional<ScriptedInput> choose(const BottomScreen &screen, const BoardPicture &map,
                                      const Corner &place);
  // (buttons only: a press on the way to goal_, A once there; none when
  // it's gone)
  std::optional<ScriptedInput> reach(const BottomScreen &screen);

  SeededRandom::Generator random_;
  bool buttonsOnly_;
  std::optional<BoardFocus::Target> goal_; // (buttons only: where the pointer's going)
  std::optional<BankDeal> deal_;           // (the bank trade the trade room was opened for)
  bool tradeMade_ = false;                 // (...made or given up: out of the room)
  int stalls_ = 0;
  // This turn (round and whose): what's been tried on the board, and the
  // build screen's row being gone to
  int round_ = -1, turn_ = -1;
  int tries_ = 0;
  int buildRow_ = 0, buildSteps_ = 0;
  // The same screen for many inputs: something isn't working (Back, then
  // End Turn)
  std::uint64_t lastLook_ = 0;
  int sameLook_ = 0;
};

} // namespace CosmicHex::Handheld
