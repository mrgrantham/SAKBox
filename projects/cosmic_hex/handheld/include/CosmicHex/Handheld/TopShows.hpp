// TopShows.hpp - what the top screen shows over the board for a while, each
// on its own: its state, its timing, and whether it's moving (so the
// screen knows to keep drawing: StillFrames). Drawing is apart, in
// TopViews.hpp, so these are tested without a screen.
//
//   DiscoveryShow  tiles turned over, each lifted, turned and set back
//                  (Discovery.hpp's timeline), the game held meanwhile; a
//                  find bringing a choice waits for it, facing you
//   SalvageShow    salvage's cards over its find, side by side as they're
//                  picked, then off to their player
//   DealtShow      the two cards dealt after buying, thrown in and turned
//   PanelShow      a view sliding down over the board and back up (another
//                  player's)
//   CardsShow      Show resources: your cards coming in one after another,
//                  and going back off the same way
//   FirstRollShow  who goes first: every player's die thrown, ties again
//   HomePayShow    a home's pay on the home die: the home's tile pulled out
//                  of the board, spun to its side, the card big then off to
//                  its player; spun again for each pay, then set back
//   Fading         something fading out and back in as it's wanted (the
//                  HUD, as the shows above take the stage and give it back)
//   RollPayShow    what a roll pays: a card from each paying planet to its
//                  owner, one a little after another; and other cards
//                  changing hands: the starting hand dealt from the bank,
//                  steals, trades, what's spent
//
// Times are seconds on one clock the app keeps (real time: these run while
// the game is held). Each answers moving(now); the app's frame asks them all.
#pragma once

#include <CosmicHex/Dice/DiceInTurn.hpp>
#include <CosmicHex/Handheld/DiceExits.hpp>
#include <CosmicHex/Handheld/Discovery.hpp>
#include <CosmicHex/Handheld/GameSounds.hpp>
#include <CosmicHex/Handheld/TableGame.hpp>

#include <ScratchPadd/Motion/Motion.hpp>

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace CosmicHex::Handheld {

// How long words take to fade in, once what they're over has settled (the
// user's: never on something still moving, and never just appearing)
inline constexpr float kSecondsWordsIn = 0.25f;
// How long a card takes to turn over, from its back to its face
// (CardFace::turnOf): the cards dealt, and every resource card revealed to
// you (salvage's, a home's pay, a roll's pay and the starting hand coming
// to you, cards gained), which come in face down and turn over once
// they're in (the user's)
inline constexpr float kSecondsTurnOver = 0.4f;

// ---------------------------------------------------------------------------
// Tiles turned over, shown one after another

class DiscoveryShow {
public:
  // A move arrived (`before` to `after`): the tiles it turned over queued,
  // the first shown from `startAt` (once the ship's slide is done). A new
  // move also forgets which tiles were shown big last time. `you`: the
  // player whose finds are shown in full, another's lighter (Discovery's
  // kBots; -1 watching: every find); none, every find in full
  void arrived(const State &before, const State &after, double startAt,
               std::optional<int> you = std::nullopt);

  // Each frame. Before a tile starts, `closeUp` draws its face sharp, true
  // if it had to (false: drawn already, or not drawn at all). Drawing takes
  // tenths of a second on a DS, so the show then starts with the next
  // frame, its lift not spent under the drawing. True while the bottom
  // map's tile is fading in (to draw it again). (Whether it holds the game
  // GameShows asks of waiting() and waitingForChoice: updateHolds)
  bool update(double now, const std::function<bool(Art::Face)> &closeUp);

  // The tile showing and where its show is; nothing before it starts
  const Discovery::Found *current() const;
  // How the tile showing is shown: in full (yours) or lighter (another's)
  const Discovery::Beats &beats() const;
  std::optional<Discovery::Moment> moment(double now) const;
  bool moving(double now) const { return moment(now).has_value(); }
  // Its close-up just drawn, its show starting with the next frame (the
  // stage its own already: GameShows)
  bool aboutToStart() const { return closeUpDrawn_ && !started_; }
  // ...started now (B pressed in that very frame: it skips it, playing)
  void startIfAboutTo(double now);
  // The tile showing on its way back down to its place
  bool goingBack(double now) const;
  bool waiting() const { return !queue_.empty(); }
  std::optional<double> startsAt() const { return startsAt_; } // (the tile showing's)
  // Not started before `until` (another show has the stage: GameShows);
  // nothing once the tile showing has started
  void waitFor(double until);
  // The tile showing's moments' sounds, on its clock (nothing before it
  // starts): lifting off the board, turning face up (a find in deep space
  // a little higher than a planet: rarer), a planet's number token
  // dropping on, and lying back down in its place (its last word: once
  // known, after a choice it waits for)
  void soundMarks(std::vector<SoundMark> &marks) const;

  // A find bringing a choice (Found::choiceAfter: salvage). Until its words
  // are in, the choice waits (choiceStillToShow: the picker doesn't open
  // yet); from then the game is let go, for the choice to be made in it
  // (waitingForChoice), and at the end of its hold the tile waits, facing
  // you, until release() (the choice made and shown: SalvageShow), then goes
  // back down as ever
  bool choiceStillToShow(double now) const;
  bool waitingForChoice(double now) const;
  void release(double now);

  // For drawing the board: a tile turned over but not back in its place
  // yet (face down there), off the board now (flying: drawn by the show),
  // and shown big since the last move (so it doesn't flip on the board too)
  bool stillToShow(Hex hex, double now) const;
  bool flying(Hex hex, double now) const;
  bool shownBig(Hex hex) const;
  // For the bottom map: the tiles waiting their turn (face down there), and
  // the one showing, fading in once it's back on the board
  std::vector<Hex> waitingAfterCurrent() const;
  struct Revealing {
    Hex hex;
    float shown;
  };
  std::optional<Revealing> revealing(double now) const;

private:
  // How far into the current tile's show it is at `now`: its time since
  // it started, stopped at the end of the hold while its choice waits
  float elapsed(double now) const;
  bool started(double now) const; // (the current tile's show has begun)

  std::vector<Discovery::Found> queue_;
  std::optional<int> you_; // (whose finds are shown in full: none, every one)
  std::optional<double> startsAt_;
  bool closeUpDrawn_ = false;
  bool started_ = false;  // (the current tile's show, from startsAt_)
  bool released_ = false; // (the current tile's choice made and shown)
  double waited_ = 0;     // (...and how long it waited for it, facing you)
  std::vector<Hex> shownBig_;
};

// ---------------------------------------------------------------------------
// Salvage: a find giving resources of the player's choice
// (Settings::salvageResources of them). Over the find's tile, facing you,
// each card picked comes up from the bottom screen into its place, side by
// side, with a pop, face down, turns over (kSecondsTurnOver), its name
// fading in, and the find's words under them dim
// so they can be seen (on a DS the words are a layer over every shape). Once
// all are taken, a moment to see them, then each flies off to its player
// (CardPlaces), one a little after the other. Yours follow the picker as you
// pick (a card changed there changes here); a bot's come as its moves do,
// the show a little faster. The find's tile waits for it
// (DiscoveryShow::release)

class SalvageShow {
public:
  static constexpr float kSecondsIn = 0.4f;   // a card up into its place
  static constexpr float kSecondsRead = 0.5f; // all taken and in: seen a moment
  static constexpr float kSecondsAway = 0.5f; // a card off to its player
  static constexpr float kStagger = 0.15f;    // each off a little after the last
  static constexpr float kBotPace = 1.4f;     // a bot's: this many times as fast
  static constexpr float kWordsDim = 0.8f;    // how far the find's words dim

  // The moves made since the last look and the game they made: a salvage
  // begun (the phase turned Salvage, or a pick came: whose, and how many are
  // still to come), and each pick taken (TakeSalvage), in order; `you` the player
  // picking on this console's picker (-1 watching: every pick a bot's)
  void saw(const std::vector<TableGame::Played> &moves, const State &state, int you, double now);
  // From `now` its cards can show (the find's tile facing you, its words
  // in): picks made before then come in from then
  void begin(double now);
  // Your picks on the picker as they are now (each frame while it's open,
  // till they're taken): a new one comes in, one changed comes in afresh,
  // one taken back goes
  void choosing(const std::vector<Resource> &picked, double now);

  // A salvage under way: from its start until its cards have landed
  bool on() const { return player_ >= 0; }
  int player() const { return player_; }
  int howMany() const { return howMany_; } // (the places side by side)
  // Begun, and nothing picked yet ("Choosing...")
  bool waitingForChoice(double now) const;
  // The cards showing: each one's place (`slot`, 0 the first picked), its
  // resource, how far it's come up (0 to 1), turned over (0 its back, 1 its
  // face), its name faded in, and how far it's flown off to its player (0
  // to 1)
  struct Card {
    int slot = 0;
    Resource resource{};
    float in = 0, turned = 0, words = 0, away = 0;
  };
  std::vector<Card> cards(double now) const;
  // How far the find's words are dimmed (0 to kWordsDim): down as the first
  // card comes up, back as the last flies off
  float dim(double now) const;
  // A card coming up, being seen, or flying
  bool moving(double now) const;
  // Over its find from its begin until its cards have landed, the pauses
  // for the picks to come too (nothing else takes the stage meanwhile)
  bool onStage(double now) const { return on() && begunAt_ && now >= *begunAt_; }
  // From the last pick taken until its cards have landed: the game waits
  // (a bot's turn goes on only then)
  bool holding() const;

  // Each frame: once its cards have landed, it's over (on() false)
  void update(double now);

private:
  struct Pick {
    Resource resource{};
    double at = 0;                 // (picked, or seen taken)
    std::optional<double> takenAt; // (its move came)
  };
  void start(int player, int howMany, int you);
  // `seconds` at this salvage's pace (a bot's quicker)
  double paced(float seconds) const { return seconds / (player_ == you_ ? 1.0f : kBotPace); }
  double inAt(std::size_t pick) const; // (when it starts up: once begun)
  // When the cards start off (all taken and in, and seen a moment), and
  // when the last lands: once known
  std::optional<double> awayAt() const;
  std::optional<double> endAt() const;

  int player_ = -1, howMany_ = 0, you_ = -1;
  std::vector<Pick> picks_;
  std::optional<double> begunAt_;
};

// ---------------------------------------------------------------------------
// The two cards dealt after buying: thrown in one after the other, then
// turned over one after the other

class DealtShow {
public:
  static constexpr float kSecondsThrow = 0.45f, kSecondsTurn = kSecondsTurnOver;
  static constexpr float kThrowStagger = 0.15f, kTurnStagger = 0.35f, kTurnAfter = 0.2f;

  // The cards to keep one of (shown till they're gone: stop())
  void deal(const std::vector<Art::Card> &cards, double now);
  void stop() { shown_.stop(); }
  // Not thrown yet: held at its start while another show has the stage
  // (thrown unseen under a home's pay, they appeared at once, turned over)
  void waitFor(double now) {
    if (on())
      shown_.start(now);
  }
  bool on() const { return shown_.on(); }
  bool moving() const { return on(); }
  double seconds(double now) const { return shown_.seconds(now); } // (since thrown)
  double thrownAt() const { return shown_.since.value_or(0); }
  const std::vector<Art::Card> &cards() const { return cards_; }

  // Card i: how far thrown in (0 to 1, eased) and turned over (0 to 1)
  float thrown(std::size_t i, double now) const;
  float turned(std::size_t i, double now) const;
  // Card i's words fading in once it's turned over (0 to 1)
  float words(std::size_t i, double now) const;
  // Still being dealt: the last card not turned over yet
  bool dealing(double now) const;
  // Its sounds (GameSounds): each card flipped as it starts to turn over
  void soundMarks(std::vector<SoundMark> &marks) const;

private:
  ScratchPadd::Motion::Showing shown_;
  std::vector<Art::Card> cards_;
};

// ---------------------------------------------------------------------------
// A view sliding down over the board, and back up when closed; another
// chosen while it's open, the views slide sideways like a carousel: the
// last one out one way as the next comes in from the other, both easing
// in and out (Lasseter's slow in and out), the next player's from the
// right (the user's: other players' views change with a movement)

class PanelShow {
public:
  static constexpr float kSecondsSwitch = 0.3f;

  explicit PanelShow(float seconds) : seconds_(seconds) {}
  void open(int which, double now);
  // Another, while it's open: `direction` 1 for the next player round
  // the table (it comes in from the right), -1 the one before
  void choose(int which, double now, int direction = 1);
  void close(double now);
  // What to draw now: which, how far down (0 above the screen, 1 in place)
  // and how far across (screen widths: 0 in place, -1 off to the left, 1
  // off to the right). One, or two while they slide past each other
  struct Drawn {
    int which;
    float down;
    float across = 0;
  };
  std::vector<Drawn> drawn(double now) const;
  // Shown: open, or still sliding back up
  bool showing(double now) const;
  bool moving(double now) const { return showing(now); }
  // How far down it is (0 above the screen, 1 in place), eased
  float down(double now) const;
  // Whether it's come all the way down and settled (covering the screen)
  bool inPlace(double now) const;
  int which() const { return which_; }

private:
  float seconds_;
  int which_ = -1, last_ = -1;
  int direction_ = 1; // (the last switch's: the next came in from the right)
  ScratchPadd::Motion::Showing opened_, closing_, switched_;
};

// ---------------------------------------------------------------------------
// Show resources: your cards easing in one after another (the piles from
// below, the action cards from above), and back off the same way

class CardsShow {
public:
  static constexpr float kSecondsCard = 0.25f, kStagger = 0.05f;
  static constexpr int kMostCards = 5 * 5 + 12; // (five piles of five, twelve cards)

  void open(double now);
  void close(double now);
  // Shown: open, or its cards still going off
  bool showing(double now) const;
  bool moving(double now) const { return showing(now); }
  // How far card `order` has come in (0 off the screen, 1 in place)
  float arrived(int order, double now) const;

private:
  ScratchPadd::Motion::Showing opened_, closing_;
};

// ---------------------------------------------------------------------------
// Who goes first (the user's): each player's die thrown into the glass in
// turn by the physics (Dice::DiceInTurn), settling on the number the game
// rolled for them, then the next; those tied throw again, together, in a
// new glass, the last round's dice warping out first (WarpOut); then the order.
// Impatient (A): the next throw at once, the moving die set down where it
// lands; once all have landed, on to the game

class FirstRollShow {
public:
  // (the waits halved, the owner's: two players with a tie took 22 s)
  static constexpr float kSecondsBetween = 0.25f;      // (after a die settles)
  static constexpr float kSecondsBetweenRounds = 0.5f; // (then the ties' new glass)
  static constexpr float kSecondsRead = 3.2f;          // (the order: sorted, then read)
  static constexpr float kSecondsSort = 0.7f;          // (a player moving into order)
  static constexpr float kSortStagger = 0.12f;         // (each after the one before)
  static constexpr float kSecondsIn = 0.6f;            // (fading in over the board, first)

  // Started for `roll`, the throws from `seed`, the physics stepped
  // `stepSeconds` at a time (PlatformProfile::diceStep), `obstacles`
  // standing in each round's glass (a desktop's pieces, the dice rolled on
  // the board: the numbers are the game's whatever the dice hit)
  void start(const FirstRoll &roll, std::uint64_t seed, double stepSeconds, double now,
             std::vector<Dice::Obstacle> obstacles = {});
  void stop();
  bool on() const { return on_; }
  bool moving() const { return on_; }
  double startedAt() const { return startedAt_; }
  // Each frame: the physics stepped to `now`, the next die thrown when it's due
  void update(double now);
  // A: the next die thrown now; once all have landed, done
  void hurry(double now);
  bool done(double now) const;

  // For drawing: this round's glass (die p, in lane p, player p's), who
  // throws this round, each player's numbers so far and when each came
  // (for the odometer), and whether the order's known
  const Dice::DiceInTurn *dice() const { return dice_.get(); }
  // ...and the last round's, warping out as a tie's begins (none once
  // gone), and how far (0 as they were, 1 gone: WarpOut::kSeconds on)
  const Dice::DiceInTurn *leaving() const { return leaving_.get(); }
  float gone(double now) const;
  // ...in seconds since they began to go (for WarpOut's shapes)
  float goingFor(double now) const { return gone(now) * WarpOut::kSeconds; }
  const std::vector<int> &throwers() const { return throwers_; }
  int round() const { return round_; }
  // Player p's settled number in round r (0: none yet, or not thrown)
  int shown(std::size_t round, int player) const;
  double shownAt(std::size_t round, int player) const;
  static constexpr double kDieSize = 0.85; // (the roll's are 1.2)
  bool allLanded() const { return finishedAt_.has_value(); }
  // How far the players have moved into their order once all have landed
  // (0 in their lanes, 1 in order: 1st on the left), after a moment: each
  // in turn (`order`: 0 the first to move), straight through time (the
  // view gives it its curve)
  float sorted(double now, int order = 0) const;
  // How far it's faded in over the board (0 to 1), the first die thrown
  // once it has (the user's: it popped up abruptly)
  float appeared(double now) const;
  // ...and its place (1st, 2nd...) fading in once it's there
  float sortedWords(double now, int order) const;

private:
  void beginRound(std::size_t round, double now);
  // The steps the physics is behind `now` (a few at most a frame)
  void stepTo(double now);
  // Each die that's landed: its number by its player's name
  void noteLanded(double now);
  // The first round's next die thrown; a tie's dice thrown together
  void throwNext(double now);
  void throwTies(double now);
  // The next round's glass, its dice readied (each a rehearsal, a moment
  // of a DS's time: one a frame, or `all` at once); whether they all are
  bool readyNextRound(bool all);
  // Who throws in `round`; a fresh glass, a lane each; the seed of round
  // `round`'s throw `i`
  std::vector<int> throwersOf(std::size_t round) const;
  std::unique_ptr<Dice::DiceInTurn> newGlass() const;
  std::uint64_t seedOf(std::size_t round, std::size_t i) const;

  FirstRoll roll_;
  std::vector<Dice::Obstacle> obstacles_;
  std::uint64_t seed_ = 0;
  double step_ = 1.0 / 60, simulated_ = 0;
  bool on_ = false;
  std::size_t round_ = 0, next_ = 0;
  std::vector<int> throwers_; // (this round's: die i is throwers_[i]'s)
  std::vector<std::vector<int>> shown_;
  std::vector<std::vector<double>> shownAt_;
  std::unique_ptr<Dice::DiceInTurn> dice_, leaving_;
  std::unique_ptr<Dice::DiceInTurn> nextRound_; // (a tie's, readied while it waits)
  std::size_t readied_ = 0;                     // (its dice readied so far)
  std::optional<double> landedAt_, finishedAt_;
  double startedAt_ = 0, leftAt_ = 0;
};

// ---------------------------------------------------------------------------
// A home's pay, when the home die is on (Settings::homeDie). The die is
// the home's own tile: it dips into the board (a wind-up), is pulled up out
// of its place, as out of a hole in space (its place left empty space, a
// ripple of space where it leaves), and along an arc to face you; it spins
// about its long axis, winding up first and slowing to the side chosen (a
// resource, or the star: the player's choice), a little past and back;
// the resource's card grows out of it, big, with what it is, then flies to
// its player (CardPlaces). A home paying more than one stays out and spins
// again as soon as the card before has turned over, quicker (its
// anticipation already seen), under that card's read, which flies off as
// the next grows (overlap: two of a home's pays took 8 s with the board
// dimmed, the longest wait of a turn); after the last it flies back over
// its place, turning face up, drops in and settles, space rippling where it
// seats.
// Grounded in docs/research/animation-whimsy.md (Lasseter: anticipation,
// arcs, slow in and out, follow-through, overlap, timing)

class HomePayShow {
public:
  // The beats of a home's show, in seconds (timing says weight: the die a
  // solid thing, slow to start and to stop; the card a light one)
  struct Beats {
    float windUp; // a dip into the board, held a moment
    float lift;   // up out of it and along an arc to face you
    float spin;   // about its long axis to the side chosen
    float card;   // the card growing out of the die, face down
    float turn;   // then turning over
    float hold;   // read it
    float away;   // the card off to its player
    float back;   // back along the arc, over its place, face up
    float drop;   // dropping in, faster and faster
    float seat;   // a sink a hair past its place, and back
    float ripple; // space rippling where it leaves, and seats
    // A home paying again: its next spin, quicker (its wind-back the same),
    // from as soon as the card before has turned over; and each of its
    // cards read this long once more come (the card before leaving as the
    // next grows)
    float again;
    float againHold;
    // The die out; a card, from growing out of the die until it leaves; a
    // pay, from its spin until its card leaves (the die's way back starts
    // as it does: overlap); a pay after another, from the card before
    // turned over until its own card leaves; and the die back
    constexpr float out() const { return windUp + lift; }
    constexpr float cardShown() const { return card + turn + hold; }
    constexpr float pay() const { return spin + cardShown(); }
    constexpr float payAgain() const { return again + card + turn + againHold; }
    constexpr float home() const { return back + drop + std::max(seat, ripple); }
    // A home paying `pays` in a row, its rolls all known, from the die's
    // wind-up to its ripple gone
    constexpr float seconds(int pays) const {
      if (pays <= 1)
        return out() + pay() + std::max(away, home());
      return out() + spin + (card + turn) * static_cast<float>(pays - 1) +
             again * static_cast<float>(pays - 1) + card + turn + againHold +
             std::max(away, home());
    }
  };
  // Your home's: the whole show at its own pace
  static constexpr Beats kYours{.windUp = 0.18f,
                                .lift = 0.65f,
                                .spin = 1.2f,
                                .card = 0.4f,
                                .turn = kSecondsTurnOver,
                                .hold = 1.0f,
                                .away = 0.5f,
                                .back = 0.6f,
                                .drop = 0.14f,
                                .seat = 0.25f,
                                .ripple = 0.45f,
                                .again = 0.7f,
                                .againHold = 0.7f};
  // A bot's home's (every home's, watching): the same show, every beat in
  // it, about twice as fast (the user's: it came every turn, 8 s for a
  // routine income), its anticipation as long as yours (the wind-up's dip,
  // and the spin's wind-back: kSecondsWindBack) and the card held a moment
  // still, to be seen
  static constexpr Beats kBots{.windUp = kYours.windUp,
                               .lift = 0.35f,
                               .spin = 0.6f,
                               .card = 0.15f,
                               .turn = 0.2f,
                               .hold = 0.3f,
                               .away = 0.35f,
                               .back = 0.35f,
                               .drop = 0.12f,
                               .seat = 0.2f,
                               .ripple = 0.3f,
                               .again = 0.45f,
                               .againHold = 0.25f};
  // The spin's wind-back (its anticipation, at every pace), and its
  // follow-through's share of it
  static constexpr float kSecondsWindBack = 0.18f, kSettleShare = 0.15f;
  // How far it dips into the board before it lifts, and sinks past its
  // place as it seats (board units)
  static constexpr float kDip = 0.12f, kSeatSink = 0.05f;
  // Its spin: back this far first (radians), at least a whole turn, and
  // this far past the side before it settles back
  static constexpr float kWindTurn = 0.35f, kOvershoot = 0.2f;

  // A pay: whose home, the die's face (0 to kResources - 1 a resource,
  // kResources the star), and the resource once known (the star's: when
  // the player has chosen)
  struct Pay {
    int player = 0;
    int face = 0;
    std::optional<Resource> resource;
    double seenAt = 0;              // (when it came, on the shows' clock)
    std::optional<double> chosenAt; // (the star's resource: when it was chosen)
    bool moreAfter = false;         // (the game said this home pays again)
    double paidUpAt = 0;            // (when the game last said it doesn't)
  };
  // The moves made since the last look, and the game they made: home die
  // rolls queued, a choice after the star filling it in; whether the home
  // that paid last pays again (its die then waits out for the next roll).
  // `you`: the player whose home's show is kYours (-1: none, watching)
  void saw(const std::vector<TableGame::Played> &moves, const State &state, int you, double now);

  // Each frame: the next home's die out once the last is back, and seen
  // out (out()). (The game is held while one shows and doesn't wait for the
  // game, the star's choice or the next roll: GameShows::updateHolds asks
  // current() and waitingForGame)
  void update(double now);

  // The first pay of the home showing (its player's); nothing when none
  const Pay *current() const { return pays_.empty() ? nullptr : &pays_.front(); }
  bool moving(double now) const;
  // Whether its die has come out (update saw it moving): it has the stage
  bool out() const { return out_; }
  // When the die showing leaves its place (or will); not before `until`
  // (another show has the stage, or B skipped another: GameShows), unless
  // it's already out
  double outAt() const { return outAt_; }
  void waitFor(double until);
  // Out and waiting for the game (the star's choice, or the next roll):
  // the game must go on for it to
  bool waitingForGame(double now) const { return waitingForGame(timeline(), now); }
  // The player whose home's tile is off the board now (out as the die),
  // so the board leaves its place empty
  std::optional<int> dieOutOf(double now) const;
  // On its way back to its place: its last card leaving, no more to come
  bool goingBack(double now) const;

  // The die at `now`: how far it's lifted (0 in its place, kHomeDieRisen
  // risen out, 1 facing you: homeDiePose's), how far it's sunk (the
  // wind-up's dip, the seat's settle), its turn about its long axis
  // (radians, 0 as it lies in the board), and space rippling at its place
  // as it leaves and once it's seated (0 to 1: spaceRipple's); `out` while
  // it's off its place (else only the ripple shows)
  struct Die {
    float lifted = 0, sink = 0, turn = 0;
    bool out = false;
    std::optional<float> ripple;
  };
  std::optional<Die> die(double now) const;
  // A card showing: which pay of the home's (0 the first), its resource,
  // how far grown (0 to 1), turned over once grown (0 its back, 1 its face),
  // held, off to its player (0 to 1) and its words faded in once it's over.
  // Two at once as a home pays again: the one before flying off as the
  // next grows; `card` the newest
  struct Card {
    int order = 0;
    Resource resource{};
    float grown = 0, turned = 0, away = 0, words = 0;
  };
  std::vector<Card> cards(double now) const;
  std::optional<Card> card(double now) const;
  // The star landed and the player's choice not made yet
  bool waitingForChoice(double now) const;
  // A star still to choose for, its die not landed on it yet (still to
  // come out, or spinning): the choice waits for it (GameShows::choiceWaits)
  bool choiceStillToShow(double now) const;

  // Where a spin from `from` (radians) ends for side `face`: past at
  // least a whole turn, the way it turns (towards negative, as
  // homeDieTurn's sides come)
  static float spinEnd(float from, int face);
  // The turn `seconds` into a spin `length` long from `from` to side
  // `face`: back a little first (anticipation: kSecondsWindBack), off fast
  // and slowing to the side (slow in), a little past it and back
  // (follow-through)
  static float spinAt(float from, int face, float seconds, float length);
  // The home showing's beats (kYours for your home, else kBots)
  const Beats &beats() const;
  // Its moments' sounds, on its clock: the die spinning off and settling on
  // its side, each card turning over, the die dropping back into its place
  // (its last word)
  void soundMarks(std::vector<SoundMark> &marks) const;

private:
  // The home showing's timeline, worked out from its pays and when what
  // they wait for came: each spin's start and, once known, its card's;
  // the die's way back once it's known no more come
  struct Spin {
    double at = 0;
    float length = 0; // (the first's Beats::spin, a later one's Beats::again)
    std::optional<double> cardAt;
  };
  struct Timeline {
    const Beats *beats = &kYours;
    double outAt = 0;
    std::size_t pays = 0; // (the home's: the first of pays_)
    std::vector<Spin> spins;
    std::optional<double> backAt;
    // Spin i's card leaving (once its card is known): its read done, or
    // the next card growing (its read cut to the next's spin)
    double cardLeaves(std::size_t i) const;
    std::optional<double> leavesAt() const; // (the last spin's card leaving)
    std::optional<double> endAt() const;
  };
  Timeline timeline() const;
  // The turn after the spins started by `now`, and where the last ended
  float turnAt(const Timeline &t, double now) const;
  bool waitingForGame(const Timeline &t, double now) const;

  std::vector<Pay> pays_;
  int you_ = -1;
  double outAt_ = 0; // (the home showing's die leaving its place)
  bool out_ = false; // (and it has: update saw it moving)
};

// ---------------------------------------------------------------------------
// What a roll pays (payouts): a card for each resource, popping out of its
// planet (a settle), then flying along an arc to its owner (your hand at
// the bottom; a bot's row of the points bars), each a little after the
// last (overlap: docs/research/animation-whimsy.md)

class RollPayShow {
public:
  static constexpr float kSecondsPop = 0.2f, kSecondsFly = 0.6f, kStagger = 0.12f;
  struct Card {
    int planet; // (its index in State::planets; -1 for one stolen)
    int player;
    Resource resource;
    int from = -1;       // (stolen or traded: from this player, or the bank)
    bool secret = false; // (stolen: seen only by the two players)
    double at = 0;       // (when it pops out, once the flight has started)
  };
  static constexpr int kBank = -2; // (a card's `from` or `player`: the bank)
  // The moves made since the last look: a roll's pay queued (from `before`,
  // the game as it was when the dice were thrown), to start once `start`
  // is called (when the dice have gone: the user's, not over the roll); and
  // each steal (after the blockade moves, or the pirate hideout's), a card
  // flying from the victim to the thief; each trade, the cards crossing
  // between the two players (or to and from the bank); and what's built,
  // its cost going to the bank (behind the ROUND hexagon); and the starting
  // hand (Settings::startCards), each card dealt from the bank round the
  // table from the first player, seen only by whoever it's dealt to
  // (`now`: cards joining a flight already under way fly from now, after
  // the last, not from the flight's start)
  void saw(const std::vector<TableGame::Played> &moves, const State &before, double now);
  void start(double now);
  bool waiting() const { return !cards_.empty() && !started_; }
  double startAt() const { return startAt_; } // (once started)
  double endsAt() const;                      // (the last card landed, once started)
  static constexpr double kSlack = 1e-9;      // (its end, give or take rounding)
  const std::vector<Card> &cards() const { return cards_; }

  // Card i's moment: how far it's popped out (0 to 1, Settle), how far
  // it's flown (0 to 1, Gentle), and how far turned over (0 its back, 1 its
  // face: over the flight's first half, for a card that turns: turnsOver);
  // nothing before it starts or after it lands
  //
  // Whether a card turns over on its way (otherwise it flies as it was):
  // one coming to you, revealed, and a roll's pay to anyone (seen by all,
  // as at a table), so a bot's turns over on its way to its row too
  static bool turnsOver(const Card &card, int you) {
    return (card.player == you && you >= 0) || (card.planet >= 0 && card.player >= 0);
  }
  struct Moment {
    float pop, fly, turned;
  };
  std::optional<Moment> at(std::size_t i, double now) const;
  bool moving(double now) const;
  double seconds() const; // (all told)
  // Its sounds (GameSounds), once started: each card flicked off as it
  // leaves its pop and landing where it flew; one stolen from `you` (-1:
  // none, watching) felt as it's taken, a low "no"
  void soundMarks(std::vector<SoundMark> &marks, int you) const;

  // Each frame: true once, as its cards have all landed (then it's over:
  // waiting() and moving() false)
  bool update(double now);

private:
  std::vector<Card> cards_;
  std::vector<int> victims_;                // (who the next steals are from, in order)
  TradeOffer offer_;                        // (the offer standing, as the moves make it)
  int counterer_ = -1;                      // (who made the counter standing)
  void cross(int from, int to, int bundle); // (a bundle's cards, from one to the other)
  double startAt_ = 0;
  bool started_ = false;
};

// ---------------------------------------------------------------------------
// An action card played, or a Charter revealed: the card rises from its
// player (your hand, or their row of the points bars) face down, turning
// over as it comes, held big in the middle to be read, then off up and
// away (to the discards); one after another, the game held meanwhile

class CardPlayShow {
public:
  static constexpr float kSecondsUp = 0.5f, kSecondsHold = 1.4f, kSecondsAway = 0.4f;
  static constexpr float kSeconds = kSecondsUp + kSecondsHold + kSecondsAway;

  struct Play {
    int player = 0;
    Art::Card card{};
  };
  // The moves made since the last look: each card played or Charter revealed
  void saw(const std::vector<TableGame::Played> &moves, double now);

  const Play *current() const { return queue_.empty() ? nullptr : &queue_.front(); }
  std::optional<double> startedAt() const { return startedAt_; } // (the current one's)
  // Not started before `until` (another show has the stage: GameShows);
  // nothing once the current one has started
  void waitFor(double until);
  // The current one's moment: risen (0 to 1), turned over (0 to 1), gone
  // (0 to 1); nothing when none shows
  struct Moment {
    float up, turned, away;
    float words; // (the card's words fading in once it's turned over)
  };
  std::optional<Moment> at(double now) const;
  bool moving(double now) const { return at(now).has_value(); }
  // Its sounds (GameSounds), once the current one's started: the card
  // flipped as it turns over
  void soundMarks(std::vector<SoundMark> &marks) const;

  // Each frame: the next card started once the last is done
  void update(double now);

private:
  std::vector<Play> queue_;
  std::optional<double> startedAt_;
  bool shown_ = false; // (the current one has been seen moving: update)
};

// ---------------------------------------------------------------------------
// Choosing a resource (the user's): the card in focus on the picker shown
// big, the next sliding in as you move to it and the last sliding out, from
// the side you moved towards

class PickShow {
public:
  static constexpr float kSecondsSlide = 0.3f;

  // Each frame: the card in focus now (nothing: no choice open)
  void show(std::optional<Resource> resource, double now);

  struct Moment {
    Resource shown;
    std::optional<Resource> leaving;
    float in;      // (0 just arrived at the side, 1 in the middle)
    float words;   // (its name fading in once it's in the middle)
    int direction; // (1: moving right, so in from the right)
  };
  std::optional<Moment> at(double now) const;
  bool moving(double now) const;

private:
  std::optional<Resource> shown_, leaving_;
  double since_ = 0;
  int direction_ = 1;
};

// ---------------------------------------------------------------------------
// Cards gained (the user's): your hand shown as Show resources shows it, the
// piles rising into view, each new card sliding down from above into the
// back of its pile, one after another; a moment to see them, then the piles
// going back down

class HandShow {
public:
  static constexpr float kSecondsPiles = 0.3f; // (the piles in, and out)
  // (a card dropping in, face down, turning over as it comes:
  // kSecondsTurnOver of it, landing face up)
  static constexpr float kSecondsCard = 0.5f, kStagger = 0.12f;
  static constexpr float kSecondsHold = 0.6f;

  // Cards gained: queued, shown from `start` (when the top screen is free;
  // gained while shown, they're shown again after)
  void gained(const Resources &added);
  void start(double now);
  bool waiting() const { return queued(); }
  std::optional<double> startedAt() const { return startedAt_; }
  // Cards gained not yet shown
  bool queued() const;
  bool showing(double now) const;
  bool moving(double now) const { return showing(now); }

  // How far the piles are up (0 below the screen, 1 in place)
  float piles(double now) const;
  // How far gained card `index` of resource `r` has slid in (0 above the
  // screen, 1 in its pile), and turned over (0 its back, 1 its face); 1 for
  // cards held before
  float card(Resource r, int index, double now) const;
  float turned(Resource r, int index, double now) const;
  const Resources &added() const { return added_; }

private:
  float seconds() const;                                    // (all told)
  float sinceCard(Resource r, int index, double now) const; // (since it started in)
  Resources added_{}, queued_{};
  std::optional<double> startedAt_;
};

// ---------------------------------------------------------------------------
// Something fading out and back in as it's wanted or not (the HUD, as a
// show takes the stage and gives it back: the user's review, it vanished
// and came back in one frame), at one pace from wherever it had got to:
// wanted again part way out, it turns back from there (whimsy rule 4:
// nothing pops)

class Fading {
public:
  explicit Fading(float seconds) : seconds_(seconds) {}
  // Each frame: whether it's wanted now
  void want(bool wanted, double now);
  // How far in it is: 0 gone, 1 all there (slow in and out)
  float shown(double now) const;
  bool moving(double now) const;

private:
  float linear(double now) const; // (how far in, straight through time)
  float seconds_;
  bool wanted_ = true;
  double turnedAt_ = 0;
  float from_ = 1; // (how far in it was when it last turned)
};

// ---------------------------------------------------------------------------
// The board's pointer (the user's): a chevron over the corner in focus,
// fading in gently when the game wants you to choose on the board (where to
// place, build or move a ship) and away while pieces move, things are built
// and turns end; gliding from corner to corner as the focus moves. When you
// choose a corner it taps it (the user's): a small lift first (Lasseter's
// anticipation), a quick drop onto whatever is there (a ship, a station,
// or the board), the build's dust where it touches, and a settle back up

class CornerPointer {
public:
  static constexpr float kSecondsFade = 0.35f, kSecondsGlide = 0.25f;

  // Each frame: the corner it should point at now, or nothing (fading away)
  void aim(std::optional<Corner> corner, double now);

  // A tap at the corner it's aimed at, once it's there (after a glide)
  void tap(double now);
  static constexpr float kSecondsLift = 0.08f, kSecondsDrop = 0.1f, kSecondsSettle = 0.3f;
  static constexpr float kLift = 0.15f; // (of the way down, up first)
  static constexpr float kSecondsDust = 0.5f;

  struct Look {
    Corner from, to; // (gliding from one to the other)
    float along;     // 0 at `from`, 1 at `to`, eased
    float shown;     // 0 gone, 1 fully in, eased
    // A tap: how far down it is toward what's at the corner (0 at its
    // usual height, 1 touching; a little below 0 in the lift before), and
    // the dust from the touch (0 to 1 as it spreads and fades), if any
    float dip = 0;
    std::optional<float> dust;
  };
  // Nothing once it's faded away (or before it's first aimed)
  std::optional<Look> at(double now) const;
  bool moving(double now) const;

private:
  float shownAt(double now) const;

  std::optional<Corner> from_, to_;
  std::optional<double> tapAt_; // (when the tap's lift starts)
  bool on_ = false;
  double fadedAt_ = 0, glidedAt_ = 0;
  float fadeFrom_ = 0; // (how shown it was when the fade turned)
};

} // namespace CosmicHex::Handheld
