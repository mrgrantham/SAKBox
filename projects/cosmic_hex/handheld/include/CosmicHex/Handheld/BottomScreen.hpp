// BottomScreen.hpp - what the bottom screen shows in a game and what a tap
// on it does: the board with its buttons; the build screen;
// the resource and player pickers; and the board again, its corners marked,
// while you choose where something goes. It decides from the rules' legal
// moves, so it has no rules of its own; the app draws what it says and
// sends the moves it makes.
//
//   screen.update(state, legal, yourMove);         // each new snapshot
//   const auto outcome = screen.tap(x, y, spotUnderTheTap);
//   if (outcome.play) send(*outcome.play);
//   screen.draw(canvas, boardPixels);              // when it's to be redrawn
//
// Touching one of your ships marks where it can go; touching a marked
// corner chooses it (touching it again, or B, puts it down), and Confirm
// (or A) moves the ship there. Builds and the start's placing go the same
// way. Taps it doesn't use (elsewhere on the board) are the app's: the
// board's pointer goes there, and touching the same place again puts the
// pointer away. The D-pad does the same on the board (BoardFocus): the
// pointer steps between your ships, the marked places and the buttons,
// choosing a marked place as it lands on it; A there is a touch there,
// and B backs out.
#pragma once

#include <CosmicHex/Handheld/BoardButtons.hpp>
#include <CosmicHex/Handheld/BoardFocus.hpp>
#include <CosmicHex/Handheld/BoardPicture.hpp>
#include <CosmicHex/Handheld/BuildMenu.hpp>
#include <CosmicHex/Handheld/CardChoices.hpp>
#include <CosmicHex/Handheld/ChoiceScreens.hpp>
#include <CosmicHex/Handheld/OtherPlayers.hpp>
#include <CosmicHex/Handheld/Pickers.hpp>
#include <CosmicHex/Handheld/Tips.hpp>
#include <CosmicHex/Handheld/TopShows.hpp>
#include <CosmicHex/Handheld/TradeRoom.hpp>
#include <CosmicHex/Handheld/TurnLog.hpp>

#include <ScratchPadd/Buttons/Buttons.hpp>
#include <ScratchPadd/Canvas/Canvas.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace CosmicHex::Handheld {

using ScratchPadd::Canvas; // (ScratchPadd/Canvas)

class BottomScreen {
public:
  enum class Mode { Board, Build, Resources, Players, Placing, Cards, Keep, Others, Trade, Log };

  BottomScreen(int width, int height);

  // The log's turns (TurnLog's last few, each in a line, for the log screen;
  // its button usable once one has ended) and how many have ended in all,
  // which keys the docked log (it changes every turn, the kept ones' count
  // stops at TurnLog::kKept); set before each update
  void setTurns(std::vector<TurnLog::Turn> turns, int ended) {
    turns_ = std::move(turns);
    turnsEnded_ = ended;
  }
  const std::vector<TurnLog::Turn> &turns() const { return turns_; }
  // The first-time tip to show over whatever it shows (GameShows says
  // which: Tips), or none
  void setTip(std::optional<Tip> tip) { tip_ = tip; }
  const std::optional<Tip> &tip() const { return tip_; }
  // Whom a game between devices waits for (bit n for player n; 0: no one),
  // said in the band at the foot over the board, in place of whose turn it is
  // or a hint: each name in its colour, or how many when they don't fit
  void setWaitingFor(std::uint8_t players) { waitingFor_ = players; }
  bool waitingShown() const;
  // A gentle hint in the band at the foot when your turn has sat idle a
  // while after the roll (GameShows says when: the polish review's,
  // nothing said what could be done next), drawn while the board shows
  // and nothing else is in the band (true if that changed: draw again)
  bool setIdleHint(bool shown);
  bool idleHintShown() const;
  // ...its words, from what you can do now: move a ship, build, trade, or
  // end the turn ("Move a ship, build, or End turn")
  std::string_view idleHintWords() const;
  // A new look at the game: the screen follows it (the resource picker
  // opens by itself when the move is a choice of resources; any other
  // screen closes when it isn't your move)
  void update(const State &state, const std::vector<Action> &legal, bool yourMove,
              bool yourRollWaits = false);

  struct Outcome {
    std::optional<Action> play; // a move to make
    bool used = false;          // the tap was this screen's (else the app's)
    bool roll = false;          // throw the dice (Roll, when your roll waits)
    bool refused = false;       // it can't do that now, and says why ("no": GameSounds)
  };
  // A tap at (x, y), with the board's spot under it in the board modes
  Outcome tap(int x, int y, const std::optional<BoardPicture::Spot> &spot);

  // The buttons on a choosing screen (the user's question: the
  // D-pad moves between its rows, cards or players, A picks and then
  // confirms, B goes back). On the board, the D-pad moves the pointer
  // (boardTargets), A does what a touch there does, and B puts down what's
  // being placed, then puts the pointer away (unused: the app's, its debug
  // list of moves while that shows)
  enum class Key { Up, Down, Left, Right, Confirm, Back };
  Outcome press(Key key);

  // Where the board's places are on the touch panel (the app's map, the
  // scripted game's), for the D-pad's pointer; without it, only the
  // buttons
  void setMap(const BoardPicture *map) { map_ = map; }
  // What the D-pad's pointer can be on now, each where it's drawn: your
  // ships that can move (on your move, on the board); while placing, where
  // it can go (the blockade's planets); and the board's usable buttons.
  // Nothing on a choosing screen
  std::vector<BoardFocus::Target> boardTargets() const;
  // What it's on: none until the D-pad's pressed, and again after a touch
  const std::optional<BoardFocus::Target> &boardFocus() const { return focus_; }
  // ...a place (for the pointer over the board: a planet's middle is its
  // corner -1), or a button (outlined as the choosing screens' are)
  std::optional<Corner> focusedPlace() const;
  std::optional<BoardButtons::Button> focusedButton() const;
  // Where the next press steps from: the pointer's target, else what's
  // chosen, else the ship touched, else the screen's middle
  HexGrid::Point focusOrigin() const;
  // Whether A throws the dice when they wait for you: unless the pointer's
  // on another of the board's buttons (A presses that one)
  bool confirmRolls() const {
    return !focusedButton() || *focusedButton() == BoardButtons::Button::Roll;
  }
  // The trade room's D-pad (ChoiceScreens::TradeFocus)
  const ChoiceScreens::TradeFocus &tradeFocus() const { return tradeFocus_; }

  Mode mode() const { return mode_; }
  // The memory the cards screen's cards take now (none once it has closed)
  std::size_t bigCardBytes() const { return bigCards_.bytes(); }
  // The resource picker's card in focus (the one a single pick takes), for
  // the top screen to show big; nothing when it isn't open
  std::optional<Resource> resourceInFocus() const;
  // The picker's choice, while it's open (its title: "Your home pays 1")
  const std::optional<Pickers::ResourceChoice> &resourceChoice() const { return resources_; }
  // The cards picked on it so far, in the order picked (salvage's two shown
  // on the top screen as they're picked); nothing when it isn't open
  const std::vector<Resource> &resourcesPicked() const;
  // While the top screen still shows what brings a choice (a find turning
  // over, its words not in yet; a home's die not landed on its star; the
  // cards dealt still turning over) or anything else still plays over the
  // board, the choice the rules ask for waits to open (the resource picker,
  // the cards to keep: GameShows::choiceWaits); let go, it opens, the
  // picker's cards coming up into place (true if the screen changed: draw
  // it again)
  bool setChoiceWaits(bool waits);

  // What's shown on the top screen for looking at, any time (the user's:
  // they pause the game while open): your resources and cards (Show
  // resources), or another player (the other players' tabs: infoPlayer()
  // whose); another tap closes it (and the log of turns: nothing on the top
  // screen, but the game held while it's read)
  enum class Info { None, Resources, Player, Log };
  Info info() const {
    // (a player's only while their tabs show, the log's while it does: a
    // picker opening by itself closes them)
    if ((info_ == Info::Player && mode_ != Mode::Others) ||
        (info_ == Info::Log && mode_ != Mode::Log))
      return Info::None;
    return info_;
  }
  int infoPlayer() const { return othersChosen_; }
  // After buying, which of the two dealt is chosen (-1: none yet), for the
  // top screen to mark it too
  int keepChosen() const { return mode_ == Mode::Keep ? keepChosen_ : -1; }
  // Debug builds: the move list button (BoardButtons::Button::MoveList),
  // and whether the list of moves shows (off at first)
  void setMoveListButton(bool shown) { moveListButton_ = shown; }
  bool showingMoveList() const { return moveListButton_ && moveList_; }
  // A move to make next, once the rules allow it (the trade room's bank
  // trade after ending the turn's offers to players): taken once
  std::optional<Action> nextQueued();
  // The trade room, for the top screen to say the deal
  const TradeRoom &trade() const { return trade_; }
  // In Placing: the corners where the chosen build, or the ship touched,
  // may go, to be marked
  std::vector<Corner> placingCorners() const;
  // ...of those, for a ship's move, the ones it needs fuel to reach (the
  // boost), to mark differently
  std::vector<Corner> placingCornersWithFuel() const;
  // Where a board button is now, its middle in pixels, if it shows and can
  // be used (to touch it: the scripted player)
  std::optional<std::array<int, 2>> buttonAt(BoardButtons::Button button) const;
  // The ship touched, whose moves are marked (an index into the state's
  // ships), to show it selected
  std::optional<int> selectedShip() const;
  // Moving the blockade (a 7, or an Enforcer): the planets it can go to,
  // to be marked
  std::vector<Hex> placingHexes() const;
  bool placingBlockade() const { return blockadePlacing_; }
  // While placing (the start's home colony and ship, a build, a ship's
  // move): what's been touched and Confirm would place, to show there;
  // nothing before a touch. Touching another marked place moves it,
  // touching it again (or B) puts it down, and Confirm (or A) places it
  std::optional<Action> chosenPlacement() const { return chosen_; }
  // Where the board's pointer (the white chevron) points while you choose
  // on the board, `touched` the place last touched that this screen didn't
  // take (the app's): the D-pad's place; the blockade's planet chosen
  // (corner -1), else the first it can go to; the place chosen; the ship
  // whose moves are marked; what was touched; else the marked place nearest
  // the board's middle. None with nothing to choose and nothing touched, or
  // once the pointer's put away: a chosen place touched again (or B) puts
  // it down and the pointer with it, not back to what was chosen before
  // (the user's), until the next touch or press
  std::optional<Corner> pointerPlace(const std::optional<Corner> &touched) const;
  // ...the pointer put away (the app's: a place it took touched again)
  void putPointerAway() { pointerAway_ = true; }

  // Feedback for a tap on a button (the user's: taps that did
  // nothing gave no sign they'd landed): the button flashes and a short
  // message says what's happening or why not. The app clears it after a
  // moment (clearFeedback), and redraws
  const std::string &message() const { return buttons_.message(); }
  bool showingFeedback() const { return buttons_.showingFeedback(); }
  // The time now (seconds, the app's clock), each frame: a pressed
  // button glows a moment, and pressing() says to draw again meanwhile;
  // and the shows' clock (the Animations setting's pace, jumping ahead when
  // B skips): the resource picker's cards come up on it
  void setTime(double now, double shows) {
    now_ = now;
    showsNow_ = shows;
  }
  // Who's who at the table (the tabs and the trade room say names), and
  // who holds the console ("you": PlayerNames::person)
  void setNames(PlayerNames names) { trade_.setNames(std::move(names)); }
  // The screens to look at closed (your cards, the other players, the log):
  // the console passed to another person
  void lookAway();
  // Whether to draw again soon: a button glowing from a press, or fading in
  // or out (BoardButtons::Fades)
  bool pressing() const {
    return buttons_.pressing(now_) || fades_.fading(now_) || actionPress().showing() ||
           pickerArriving();
  }
  void clearFeedback();

  // Whether a screen to look at is open (your cards, the other players):
  // its buttons work whoever's move it is
  bool looking() const {
    return mode_ == Mode::Cards || mode_ == Mode::Others || mode_ == Mode::Log;
  }
  // Whether a choosing screen covers the board (else the board shows, with
  // the buttons over it)
  bool coversBoard() const {
    return mode_ == Mode::Build || mode_ == Mode::Resources || mode_ == Mode::Players ||
           mode_ == Mode::Cards || mode_ == Mode::Keep || mode_ == Mode::Others ||
           mode_ == Mode::Trade || mode_ == Mode::Log;
  }
  // The choosing screen, onto `canvas`, when one covers the board (a tip
  // over it)
  void draw(Canvas &canvas);
  // The buttons, and a tapped button's message (a tip over them), over the
  // board's own pixels (Canvas::over: no copy of the map)
  void drawOverBoard(Canvas &board);
  // Whose turn the band at the foot says it is, over the board while it
  // isn't yours (the user's review: the touch screen looked the same whoever's
  // turn it was): theirs; nothing on yours, or while the band says something
  // else (whom the game waits for, say)
  std::optional<int> turnShown() const;
  // The areas drawOverBoard draws on now: the map under them is drawn
  // again before they are (BoardPicture::redrawNext), now and after they
  // change, so each is drawn over the map once
  std::vector<BoardPicture::Area> overBoardAreas() const;
  // Draws one of its pictures (cards, icons) not yet drawn, for spare
  // frames; whether they're all ready
  bool prepare();

  // The screens it can show at once beside its main one (its modes, drawn
  // above), where there's room for them: a desktop's dock (the app's list,
  // ScreenLayout.hpp's kDockPanels); a console shows its main one alone.
  // Each is drawn from the same state as the main one, onto a canvas of
  // its own size
  //   Players  every other player at a glance (PlayersPanel.hpp)
  //   Log      the latest turns, open (no foot: nothing to press)
  enum class Panel { Players, Log };
  void drawPanel(Panel panel, Canvas &canvas);
  // What a panel shows, as numbers: the same while it would be drawn the
  // same (the dock draws one again only when it changes)
  std::vector<int> panelKey(Panel panel) const;

private:
  // press() without its refusal noted (refused_)
  Outcome pressKey(Key key);
  // Says why a touch or a button can't do that now; the outcome's refused
  void refuse(std::string why);
  bool refused_ = false; // (since the tap or press began)

  int width_, height_;
  Mode mode_ = Mode::Board;
  std::optional<Tip> tip_;      // (setTip)
  std::uint8_t waitingFor_ = 0; // (setWaitingFor)
  bool idleHint_ = false;       // (setIdleHint)
  void drawChoosing(Canvas &canvas);
  void drawWaiting(Canvas &canvas) const;
  State state_;
  std::vector<Action> legal_;
  bool yourMove_ = false;
  BoardButtons::Situation situation_;
  std::vector<BuildRow> rows_;
  int buildChosen_ = -1;
  std::vector<Action> placing_;     // (Placing: the chosen build's actions)
  std::vector<bool> placingFuel_;   // (a ship's moves: each one's fuel needed)
  int placingShip_ = -1;            // (a ship's moves: whose)
  bool placingEndsTrading_ = false; // (and building ends the turn's offers first)
  // A ship's moves (an index into the state's ships), as tap and the D-pad
  // offer them; with `fuel`, whether each needs one (the boost)
  std::vector<Action> shipMoves(int index, std::vector<bool> *fuel = nullptr) const;
  // A touch's work (tap's, and A's on the board: a touch where the
  // pointer is)
  Outcome touch(int x, int y, const std::optional<BoardPicture::Spot> &spot);
  // ...in each mode (Board and Placing share the board's, a button first)
  Outcome touchBoard(int x, int y, const std::optional<BoardPicture::Spot> &spot);
  Outcome touchButton(int touched);
  Outcome touchBuild(int x, int y);
  Outcome touchResources(int x, int y);
  Outcome touchPlayers(int x, int y);
  Outcome touchCards(int x, int y);
  Outcome touchTrade(int x, int y);
  Outcome touchOthers(int x, int y);
  Outcome touchLog(int x, int y);
  Outcome touchKeep(int x, int y);
  // The D-pad on the board (press's, in Board and Placing)
  Outcome pressOnBoard(Key key);
  const BoardPicture *map_ = nullptr;       // (setMap)
  std::optional<BoardFocus::Target> focus_; // (the D-pad's pointer)
  void dropStaleFocus();                    // (gone from boardTargets: none)
  void letGoOfClosedCards(); // (the cards screen's, when it isn't showing: their memory freed)
  std::optional<Action> placingAt(const Corner &place) const; // (the place's move)
  // The trade room's D-pad: rows and cards, the buttons at its foot
  ChoiceScreens::TradeFocus tradeFocus_;
  Outcome pressInTrade(Key key);
  void openTrade(); // (the trade room, its D-pad on the tabs)
  // A build's move: at once, or after ending the turn's offers to players
  Outcome build(const Action &action, bool endsTrading);
  // A row chosen on the build screen: placed on the board (placeOnBoard),
  // or, with nowhere on the board (a card), bought at once
  Outcome startBuilding(const BuildRow &row);
  // Where to put something, chosen on the board: `places` marked, a touch
  // choosing one (a single place chosen already, the pointer on it), Confirm
  // or A placing it
  void placeOnBoard(std::vector<Action> places, bool endsTrading);
  bool startPlacing_ = false;    // (Placing: the start's)
  bool blockadePlacing_ = false; // (Placing: the blockade's planet)
  bool blockadeSaid_ = false;    // (nowhere to go: said, the move queued, once while it's yours)
  void followBlockade(const State &state, const std::vector<Action> &legal);
  std::optional<Action> chosen_; // (Placing: touched, for Confirm to place)
  bool pointerAway_ = false;     // (pointerPlace: put away, until the next touch or press)
  Outcome confirmChosen();       // (Confirm or A: what's chosen, placed)
  BoardButtons::Fades fades_;    // (buttons coming and going)
  std::optional<Pickers::ResourceChoice> resources_;
  std::vector<Resource> picked_;
  bool resourcesCanGoBack_ = false;
  std::optional<Pickers::PlayerChoice> players_;
  int playerChosen_ = -1, cardChosen_ = -1;
  int resourceFocus_ = 0; // (the D-pad's card on the resource picker)
  void openPicker(Pickers::ResourceChoice choice, bool canGoBack);
  void focusNextResource(int direction);
  Outcome takePicked();   // (Take, or A once enough are picked: their moves)
  CardsShow resourcesIn_; // (the picker's cards coming up as it opens)
  bool pickerArriving() const;
  bool choiceWaits_ = false;   // (setChoiceWaits)
  bool yourRollWaits_ = false; // (as last followed)
  bool queuedReady() const;    // (a queued move the rules allow now: sent next)
  std::vector<HeldCard> held_; // (the cards screen: your cards)
  int heldChosen_ = -1;
  std::optional<KeepChoice> keep_; // (after buying: the two to keep one of)
  int keepChosen_ = -1;
  double now_ = 0, showsNow_ = 0;                  // (setTime)
  bool moveListButton_ = false, moveList_ = false; // (debug builds' list of moves)
  TradeRoom trade_;                                // (the trade room)
  std::vector<Action> queued_;                     // (its moves still to make)
  std::vector<PlayerView> others_;                 // (the other players' tabs)
  std::vector<TurnLog::Turn> turns_;               // (the log's turns: setTurns)
  int turnsEnded_ = 0;                             // (and how many have ended: setTurns)
  int logFirst_ = 0; // (the log: how many of the latest are scrolled past)
  int othersChosen_ = -1;
  Info info_ = Info::None;
  // The board's buttons (ScratchPadd's Buttons: placed by BoardButtons'
  // layout, their flash and message when tapped)
  ScratchPadd::Buttons::Panel buttons_;
  void layOutButtons(); // (buttons_ from the layout, for the situation now)
  // The band at the foot, between the bottom corners' buttons (Roll's and
  // End Turn's): the placing's hint, or whose turn it is
  ScratchPadd::Buttons::Area footBand() const;
  // A choosing screen's Back, go or Decline button touched: it glows and
  // sinks a moment (ChoiceScreens::Press)
  ChoiceScreens::Press actionPress_;
  ChoiceScreens::Press actionPress() const; // (as it shows now)
  Outcome useChosenCard();                  // (the cards screen's Play or Reveal)
  // Whose eyes it's for: the person holding the console (watching, or
  // while it's passed, the first seat's place, as ever)
  int you() const { return std::max(0, trade_.names().person()); }
  // (update's work: the screen following the game)
  void follow(const State &state, const std::vector<Action> &legal, bool yourMove,
              bool yourRollWaits);
  void closeView();           // (the other players' or the log's Back: the board again)
  Outcome confirmTrade();     // (the trade room's Trade, Offer, Accept or Counter)
  void backFromTrade();       // (its Back: from countering, the offer again)
  CardSprites cards_;         // (the resource picker's, and the player picker's backs)
  CardSprites tradeCards_;    // (the trade room's: tradeLayout's)
  CardSprites bigCards_;      // (the cards screen's and the keep screen's: cardsLayout's)
  CardSprites panelBacks_{0}; // (the docked other players' backs: PlayersPanel's)
  ResourceIcons costIcons_;   // (the build screen's costs)
  std::array<std::vector<Canvas::Colour>, Art::kIcons> icons_;
  int iconSize_ = 0;
};

} // namespace CosmicHex::Handheld
