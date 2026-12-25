// Discovery.hpp - a tile turned over, shown big on the top screen (the
// user's: "show a large view of the finds and planets on the top screen
// when they get discovered"; designed in the roadmap's discovery mock-up).
// The tile lifts off the board and flies up to face you, face down; it
// turns over, its name and what it gives beside it; a planet's number
// token drops onto it and settles; it holds, then flies back and lies
// down flat in its place. Only then does the bottom screen's map show it,
// fading in.
//
//   const auto found = Discovery::between(before, after); // the tiles turned over
//   const Discovery::Moment m = Discovery::at(seconds);    // where the show is
//   m.up, m.turn, m.chip, m.down, m.fade                  // each 0 to 1
//
// No drawing here: the app draws from the Moment (and it's tested on its
// own).
#pragma once

#include <CosmicHex/Art.hpp>
#include <CosmicHex/Rules.hpp>

#include <string>
#include <vector>

namespace CosmicHex::Handheld::Discovery {

// A tile turned over: where, its faces, its number (a planet's, else 0),
// and its words
struct Found {
  Hex hex;
  bool planet = true; // (else a deep-space find)
  Art::Face faceDown, face;
  int number = 0;
  int by = 0;        // the player whose ship turned it over
  std::string name;  // "Gas giant", "Ancient ruins"
  std::string gives; // "Fuel on a 6", "+2 badges"
  // A find that brings a choice (salvage: resources of the player's
  // choosing): its show waits for it (DiscoveryShow, SalvageShow)
  bool choiceAfter = false;
};

// The tiles turned over from `before` to `after`, planets first
std::vector<Found> between(const State &before, const State &after);

// The show's parts, in seconds, and how it looks: your finds in full; a
// bot's lighter (every find, watching), the same show quicker, smaller and
// dimming the board less, so another's find is a beat of the turn and
// yours the moment (Schell, The Art of Game Design 2nd ed. ch. 16, Lens #68
// Moments, p. 282, and Lens #69 The Interest Curve, p. 287: a bot's turn
// with three finds took 11 s, each at full size)
struct Beats {
  float up;      // lifting off the board, face down
  float turn;    // turning over, facing you
  float chip;    // the number dropping on
  float wordsIn; // words fading in, once settled
  float hold;    // read it
  float down;    // back down flat in its place
  float fade;    // the bottom screen's tile fading in
  float size;    // the tile facing you, of the room its words leave it
  float dim;     // how far it dims the board, of a show's usual dimming
  // When it leaves the board (its lift's first fifth is a dip into it, the
  // wind-up); the whole show; when its name and what it gives are all in;
  // and when its hold ends and it starts back down
  constexpr float liftsOff() const { return 0.2f * up; }
  constexpr float seconds() const { return up + turn + chip + hold + down + fade; }
  constexpr float toWords() const { return up + turn + wordsIn; }
  constexpr float toDown() const { return up + turn + chip + hold; }
};
inline constexpr Beats kYours{.up = 0.6f,
                              .turn = 0.5f,
                              .chip = 0.4f,
                              .wordsIn = 0.25f,
                              .hold = 1.4f,
                              .down = 0.6f,
                              .fade = 0.4f,
                              .size = 1,
                              .dim = 1};
// (about half the time, the name still read a moment: 2.25 s, where yours
// take 3.9)
inline constexpr Beats kBots{.up = 0.35f,
                             .turn = 0.3f,
                             .chip = 0.3f,
                             .wordsIn = 0.2f,
                             .hold = 0.6f,
                             .down = 0.4f,
                             .fade = 0.3f,
                             .size = 0.7f,
                             .dim = 0.5f};
// Your finds' parts (kYours), by name
inline constexpr float kSecondsUp = kYours.up;
inline constexpr float kSecondsTurn = kYours.turn;
inline constexpr float kSecondsWordsIn = kYours.wordsIn;
inline constexpr float kSecondsHold = kYours.hold;
inline constexpr float kSecondsDown = kYours.down;
inline constexpr float kSecondsFade = kYours.fade;
inline constexpr float kSecondsLiftsOff = kYours.liftsOff();
inline constexpr float kSeconds = kYours.seconds();
inline constexpr float kSecondsToWords = kYours.toWords();
inline constexpr float kSecondsToDown = kYours.toDown();

// Where the show is, `seconds` in: each part 0 (not begun) to 1 (done),
// eased (Motion)
// (docs/research/animation-whimsy.md: a wind-up before it lifts, a settle
// as it lands, an arc between)
struct Moment {
  float up = 0;   // 0 on the board, 1 facing you: a small dip first (the
                  // wind-up, below 0), then Gentle
  float turn = 0; // face down at 0, face up at 1 (Gentle)
  float chip = 0; // the token's drop (Settle: a small bounce)
  float down = 0; // 0 facing you, 1 back flat on the board: Settle, past 1
                  // a hair (it sinks a touch and comes back)
  float fade = 0; // the bottom screen's tile: 0 face down, 1 shown
  // Words fading in once what they're over has settled (the user's): its
  // name and what it gives once it's turned over, the token's number once
  // the token's down (0 none yet, 1 all there)
  float named = 0, numbered = 0;
  // Seconds since its face showed (halfway through its turn) and since its
  // number token was down: its flourishes' clocks (PlanetFlourish); below 0
  // before
  float sinceFaceUp = -1, sinceNumber = -1;
  bool back = false; // (down's time is up: it lies on the board again)
  bool done = false;
  // How far off the board it is: 0 on it, 1 facing you
  float lifted() const { return up * (1 - down); }
};
Moment at(float seconds, const Beats &beats = kYours);

} // namespace CosmicHex::Handheld::Discovery
