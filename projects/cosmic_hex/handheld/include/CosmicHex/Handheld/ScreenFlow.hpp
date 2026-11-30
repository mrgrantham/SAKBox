// ScreenFlow.hpp - which screen the console shows, and what moves it on
// (the user's review of its state diagram; White, Making
// Embedded Systems, "State Machines": the states drawn first, then kept
// apart so each can be tested). The screens:
//
//   Title     the 3D title on top; Play, Settings or Quit below
//   Settings  the title on top; your name below (SettingsScreen)
//   HowToPlay the title on top; How to play's pages below (HowToPlay)
//   Setup     the game's settings below (StartMenu), the board on top
//   People    who's playing, for several people on one console: their
//             names below (PeopleScreen), the board on top
//   Game      playing, or watching the bots
//   Paused    the game held, a menu below: Resume, Restart, Title, Quit
//   Won       the results below (ResultsScreen), who won over the title on
//             top; A, B or a tap for the title
//
//   Title --Play--> Setup --Start--> Game --someone wins--> Won --any--> Title
//                   Setup --Back--> Title
//                   Setup --People--> People --Start--> Game
//                                     People --Back--> Setup
//   Title --Settings--> Settings --Back--> Title
//   Title --HowToPlay--> HowToPlay --Back--> Title
//   Game --START--> Paused --Resume--> Game
//                   Paused --Restart--> Game (a new game, the same settings)
//                   Paused --Title--> Title,  Paused --Quit--> (the app ends)
//   Title --Quit--> (the app ends)
//
// The dice's own stages (thrown, showing, pulled away) are within Game.
//
//   ScreenFlow flow;
//   const auto step = flow.on(ScreenFlow::Event::Play);   // Title -> Setup
//   if (step.startGame) ...                                // what to do
#pragma once

#include <cstdint>

namespace CosmicHex::Handheld {

class ScreenFlow {
public:
  enum class Screen : std::uint8_t { Title, Setup, People, Game, Paused, Won, Settings, HowToPlay };
  enum class Event : std::uint8_t {
    Play,      // (Title) to the game's setup
    Settings,  // (Title) to the settings
    HowToPlay, // (Title) to How to play
    Start,     // (Setup, People) begin the game as set
    People,    // (Setup) to who's playing: several people on one console
    Back,      // (Setup, Settings, HowToPlay) back to the title; (People) the setup
    Pause,     // (Game) START: hold it, with the menu
    Resume,    // (Paused) back to the game
    Restart,   // (Paused) a new game, the same settings
    ToTitle,   // (Paused) leave the game for the title
    Quit,      // (Title, Paused) end the app
    GameWon,   // (Game) someone has won
    Continue,  // (Won) any button: to the title
  };
  // What an event asks the app to do, beside changing the screen
  struct Step {
    bool changed = false;   // the screen changed (redraw the bottom screen)
    bool startGame = false; // begin a game with the setup's settings
    bool stopGame = false;  // the game is left (pausing doesn't stop it)
    bool holdGame = false;  // pause (true) or carry on (false) the game, when holdChanged
    bool holdChanged = false;
    bool quit = false; // end the app
  };

  Screen screen() const { return screen_; }

  // An event: the step it makes, or nothing if it means nothing here
  Step on(Event event);

private:
  Screen screen_ = Screen::Title;
};

} // namespace CosmicHex::Handheld
