// Tips.hpp - the first-time tips (the polish review's: nothing told a new
// player the goal or how points are made): a short note on the touch panel
// the first time each moment comes in a game you play, once each, ever
// (kept on the card with the settings, as Tips::word writes them):
//
//   Roll    your roll first waits for you
//   Build   your move first offers something to build
//   Trade   the trade room first opens (you open it, or an offer comes)
//   Find    a tile in deep space is first turned over (anyone's)
//   Card    an action card is first played, or a Charter revealed
//
// The note doesn't hold the game: each moment waits for you anyway (your
// roll, your move), or a show holds it (a find, a card played). A or a
// touch closes it, and the press does nothing else; the next waiting
// shows then. The settings' Tips row turns them off, and on again brings
// every one back. GameShows says which shows; BottomScreen draws it.
//
//   Tips tips = Tips::from(saved);                // "On roll find"
//   if (tips.take(Tip::Roll)) show(Tip::Roll);    // its moment: shown once
//   drawTip(canvas, Tip::Roll);                   // over the touch panel
#pragma once

#include <CosmicHex/Handheld/TableSnapshot.hpp>
#include <CosmicHex/Handheld/TextMeasure.hpp>

#include <ScratchPadd/Canvas/Canvas.hpp>

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace CosmicHex::Handheld {

enum class Tip : std::uint8_t { Roll, Build, Trade, Find, Card };
inline constexpr std::array kTips{Tip::Roll, Tip::Build, Tip::Trade, Tip::Find, Tip::Card};

// A tip's heading and what it says, short and plain
struct TipWords {
  std::string_view title, words;
};
TipWords wordsOf(Tip tip);
// Its name on the card ("roll")
std::string_view nameOf(Tip tip);

// Whether tips are on, and which have been shown
class Tips {
public:
  bool on() const { return on_; }
  // On again: every tip shown again, each at its moment
  void setOn(bool on);
  bool seen(Tip tip) const { return (seen_ & bitOf(tip)) != 0; }
  // A tip's moment: true if it's to show now (on, and not seen yet), and
  // from now on it's seen
  bool take(Tip tip);
  // As kept on the card: "Off", or "On" and the tips seen ("On roll find")
  std::string word() const;
  // ...and read back (anything else: on, none seen)
  static Tips from(std::string_view word);
  bool operator==(const Tips &) const = default;

private:
  static std::uint8_t bitOf(Tip tip) {
    return static_cast<std::uint8_t>(1U << static_cast<unsigned>(tip));
  }
  bool on_ = true;
  std::uint8_t seen_ = 0;
};

// The moments a new state brings you, playing (the person holding the console), but the trade
// room's (the touch panel's own): your roll waiting, something to build on
// your move, a find turned over, a card played or a Charter revealed
std::vector<Tip> tipMoments(const TableSnapshot &snapshot, bool yourRollWaits);

// Where a tip's note goes on the touch panel, `width` x `height` (a DS's
// pixels in proportion): a panel across the upper board, under the top
// buttons; its heading, its words wrapped to it, and how to close it
struct TipLayout {
  float x = 0, y = 0, w = 0, h = 0;
  float titleMiddle = 0;
  std::vector<std::string> lines;
  float linesTop = 0, lineHeight = 0;
  float closeMiddle = 0;
};
TipLayout tipLayout(Tip tip, int width, int height, TextMeasure measure = {});
// The note drawn over whatever the touch panel shows (laid out in the
// font it's drawn in: the platform's, or a test's)
void drawTip(ScratchPadd::Canvas &canvas, Tip tip, TextMeasure measure = {});

} // namespace CosmicHex::Handheld
