// GameSettings.hpp - the settings that shape a game, as values: how much it
// animates (Animations), the bots' pace (Bots) and whose ship moves the
// camera comes close for (CloseUps), each with its word (on the settings
// screen, and on the card) and back. The settings screen (SettingsScreen)
// shows and changes them; the table's messages (TableMessages) and the
// shows (GameShows) only need the values, so they include this alone.
//
//   const Animations animations = animationsFrom("Quick").value_or(Animations::Full);
//   const double rate = rateOf(animations); // 2
#pragma once

#include <optional>
#include <string_view>

namespace CosmicHex::Handheld {

// How much the game animates: in full; quickly (twice as fast); or off
// (each animation straight to its end, as B skips one)
enum class Animations { Full, Quick, Off };
// Its word (on the screen, and on the card), and back
std::string_view wordOf(Animations animations);
std::optional<Animations> animationsFrom(std::string_view word);
// How fast animations run against real time
double rateOf(Animations animations);

// The bots' pace (the user's: a whole round was mostly watching the bots):
// Normal, or Quick: a bot's turn kQuickBotsRate times as fast, its shows
// on the stage, its thinking and the table's time between its moves; your
// own turn as it is, whichever
enum class Bots { Normal, Quick };
inline constexpr double kQuickBotsRate = 2;
std::string_view wordOf(Bots bots);
std::optional<Bots> botsFrom(std::string_view word);
// How many times as fast a bot's turn goes
double rateOf(Bots bots);

// Whose ship moves the camera comes close for (CameraRig, ShipCloseUp: the
// Zoom button): everyone's (a bot's and another person's too, the
// first), only yours (the person holding the console's), or no one's. One
// setting with three choices, not a second one beside it: the DS's four
// rows are full, and Animations Off already leaves every show out
enum class CloseUps { Everyone, Yours, Off };
std::string_view wordOf(CloseUps closeUps);
// (the first settings' "On" was everyone's)
std::optional<CloseUps> closeUpsFrom(std::string_view word);

} // namespace CosmicHex::Handheld
