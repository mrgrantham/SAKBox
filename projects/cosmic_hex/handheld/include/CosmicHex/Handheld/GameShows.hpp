// GameShows.hpp - what the stage shows of a game as it goes, apart from
// drawing it: each new state's shows started (the pieces' moves, the
// banners, a discovery, a home's pay, the cards flying, a card played, the
// cards dealt, your hand, the points' outline), each frame's shows moved
// on, the game held while they play, the dice thrown, B's skip, and which
// show is drawn over the board. The app (ScreenPadd) draws what it says
// and sends the table what it asks (Hooks); the scripted player's runs
// (ScriptedPlay) drive the same code on a clock of their own, with no
// screens, and read what it logged (ShowLog).
//
//   GameShows shows(stageWidth);
//   shows.setHooks({.hold = ..., .play = ..., .diceRolled = ...});
//   shows.setSounds(&sounds);                     // (GameSounds: what they sound like)
//   shows.startGame(playing, names, comingDown);
//   shows.setNow(now); shows.arrive(snapshot);    // each new state
//   shows.setNow(now); shows.frame();             // each frame
//   switch (shows.overBoard()) ...                // what to draw over the board
#pragma once

#include <CosmicHex/Handheld/BoardMotion.hpp>
#include <CosmicHex/Handheld/BottomScreen.hpp>
#include <CosmicHex/Handheld/CameraRig.hpp>
#include <CosmicHex/Handheld/GameSettings.hpp>
#include <CosmicHex/Handheld/GameSounds.hpp>
#include <CosmicHex/Handheld/Pickers.hpp>
#include <CosmicHex/Handheld/Platform.hpp>
#include <CosmicHex/Handheld/PlayerNames.hpp>
#include <CosmicHex/Handheld/RollDice.hpp>
#include <CosmicHex/Handheld/ScorePops.hpp>
#include <CosmicHex/Handheld/ShipCloseUp.hpp>
#include <CosmicHex/Handheld/ShowLog.hpp>
#include <CosmicHex/Handheld/ShowTimes.hpp>
#include <CosmicHex/Handheld/TableSnapshot.hpp>
#include <CosmicHex/Handheld/Tips.hpp>
#include <CosmicHex/Handheld/TopShows.hpp>
#include <CosmicHex/Handheld/TradeArrival.hpp>
#include <CosmicHex/Handheld/TurnLog.hpp>
#include <CosmicHex/Handheld/WinCelebration.hpp>
#include <ScratchPadd/Banner/Banner.hpp>
#include <ScratchPadd/GameClock.hpp>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace CosmicHex::Handheld {

class GameShows {
public:
  using RealClock = ScratchPadd::GameClock::RealClock;

  // What dice are thrown: a roll's, or who goes first's
  enum class Thrown : std::uint8_t { Roll, WhoGoesFirst };

  // Why the game is held, if it is: one bit each. The table is told to hold
  // while any is set or you've paused, and to go on once none is
  enum class Hold : std::uint8_t {
    Start = 1,     // (the board coming down, who goes first)
    Menu = 2,      // (the pause menu)
    Info = 4,      // (Show resources, another player's panel)
    Discovery = 8, // (a tile shown big)
    HomePay = 16,  // (a home's pay)
    RollPay = 32,  // (a roll's pay)
    CardPlay = 64, // (an action card played)
    Stage = 128    // (the board's pieces still moving, a banner sweeping)
  };

  // What the app does for it: tell the table to hold or go on, make a
  // move, send the dice's faces; draw a discovered tile's face sharp before
  // it's shown big
  struct Hooks {
    std::function<void(bool held)> hold;
    std::function<void(const Action &move)> play;
    std::function<void(int first, int second)> diceRolled;
    std::function<void(Art::Face face)> closeUpTile;
    // (a first-time tip just shown: which are seen now, to keep on the card)
    std::function<void(const Tips &tips)> tipsSeen;
    // (the console passed to the person it waits for: they've taken it)
    std::function<void()> takeConsole;
#if defined(COSMIC_HEX_DESKTOP)
    // (dice about to be thrown, a roll's or who goes first's: what stands
    // in their glass, laid on the board where a desktop rolls them there
    // and its pieces in the way; none elsewhere, and a console has none)
    std::function<std::vector<Dice::Obstacle>(Thrown)> diceObstacles;
#endif
  };

  // What's drawn over the board now (one at a time: on a DS words are on a
  // layer over every shape), else the HUD and the banner
  enum class OverBoard : std::uint8_t {
    FirstRoll,
    OtherPlayers,
    Discovery,
    Pick,
    Salvage,
    HomePay,
    CardPlay,
    Dealt,
    Hud
  };

  // `stageWidth`: the banner's screen, in pixels; `start`: the clocks' start
  explicit GameShows(float stageWidth, RealClock::time_point start = RealClock::now());
  // ...the stage's width since (a desktop window's, resized)
  void setStageWidth(float stageWidth) { banner_.setScreenWidth(stageWidth); }

  void setHooks(Hooks hooks) { hooks_ = std::move(hooks); }
  // The touch panel's screen, followed (its picker, its views) and kept
  // following the game (BottomScreen::update)
  void setBottomScreen(BottomScreen *screen) { bottomScreen_ = screen; }
  // Each show's start, moves and end recorded (nothing: not recorded)
  void setLog(ShowLog *log) { log_ = log; }
  // What the shows and touches sound like (nothing: silent): each show's
  // moments played as its clock reaches them, so the sound stays with the
  // picture
  void setSounds(GameSounds *sounds) { sounds_ = sounds; }
  // A touch or a button's answer, at once: a tap, or "no" when it can't do
  // anything now (BottomScreen's refused)
  void answerTouch(bool refused = false);
  void answerTouch(const BottomScreen::Outcome &outcome) { answerTouch(outcome.refused); }
  // ...and a button on the touch panel's screens, if it did something (a
  // press with nothing to do is silent)
  void answerPress(const BottomScreen::Outcome &outcome) {
    if (outcome.used || outcome.refused || outcome.play || outcome.roll)
      answerTouch(outcome);
  }
  // The Animations setting: the clocks' pace, and Off skipping every show
  void setAnimations(Animations animations);
  // The Bots setting: Quick, the clocks rateOf(Bots) times as fast through
  // a bot's turn (watching, every turn), yours at the Animations' pace
  void setBots(Bots bots);
  // The Zoom setting: whose ship moves are shown close up (ShipCloseUp,
  // the camera coming close: CameraRig), the rest as every piece moves
  void setCloseUps(CloseUps closeUps) { closeUps_ = closeUps; }
  // A ship of yours picked to move, where it is or where it's to go (the
  // app's: the corner the camera follows), or nothing picked: the camera
  // comes close to it, not as low as for a flight, as you choose, and
  // eases back once nothing is picked. Only as you play, with the Zoom
  // setting on for your moves
  void pickShip(std::optional<ScratchPadd::Scene::Vector3> at);
  // How long the camera stays close after a ship lands (seconds), for a
  // next move to pan to or a ship to be picked, before it eases back
  static constexpr double kSecondsHeldClose = 1;
  // The gap between one banner gone and the next waiting coming in (the
  // game's seconds): a beat to see the first has ended
  static constexpr double kSecondsBetweenBanners = 0.3;
  // Whether the game's screen shows (not the pause menu, the title)
  void setInGame(bool inGame) { inGame_ = inGame; }
  // The first-time tips (Tips): on or off, and which have been shown (the
  // card's); each shown at its moment in a game you play, once, on the touch
  // panel, the next waiting its turn
  void setTips(Tips tips) { tips_ = tips; }
  const Tips &tips() const { return tips_; }
  const std::optional<Tip> &tip() const { return tip_; }
  // A or a touch while a tip shows: it's closed (true), and the press does
  // nothing else
  bool closeTip();
  // With tips on, your turn after the roll left idle this long (no touch or
  // button, nothing playing over the board, no tip showing): a gentle hint
  // at the foot of what to do next (BottomScreen::setIdleHint), gone at the
  // next touch. Never on a bot's turn, nor watching
  static constexpr double kIdleHintSeconds = 8;

  // The time now (real time), before each frame and each new state
  void setNow(RealClock::time_point now) { now_ = now; }
  // The game's own time (moves animate and dice roll on it; it stops while
  // the game is held), and the shows' (real time at the Animations
  // setting's pace, jumping ahead when an animation's skipped; it runs
  // while the game's held)
  double gameNow() const { return gameClock_.seconds(now_); }
  double showsNow() const { return showClock_.seconds(now_); }

  // A game: playing (people at the table: `names` says which seats) or
  // watching, its names, and whether the board is coming down first
  // (holding the game till who goes first is done)
  void startGame(bool playing, PlayerNames names, bool comingDown);
  void stopGame();
  // The board has come down: a moment to look at it, then who goes first
  void boardDown();
  // Who goes first, now (A while looking at the board)
  void startFirstRoll();
  // A: the next die of who goes first now; once all have landed, on
  void hurryFirstRoll();

  // A new state from the table: what moved animated, and the shows it
  // brings started, in this order (each show is timed after the ones
  // before it); the touch panel following it
  void arrive(const TableSnapshot &snapshot);
  // Each frame: the views you opened followed, the start's steps, the
  // dice, and every show moved on
  void frame();

  // Whether something is animating that B can take to its end, and B
  // itself (`pressed`: B; else the Animations setting, every frame)
  bool skippable() const;
  void skip(bool pressed);
  // The trade screen still coming down put in place at once, and nothing
  // else (a tap or a button on the touch panel as it comes): its banner
  // sweeps on with the offer's words. B (skip) ends both
  void tradeScreenInPlace();
  // A ship's close-up playing (ShipCloseUp: the camera near a ship that
  // moves), and ending it at once, as a touch, a click or any key does:
  // the pieces where they were going, the table let go, what the move
  // turned over shown next, and the camera easing back without waiting
  // (true if one was playing)
  bool closeUpPlaying() const;
  bool endCloseUp();

  // You've paused a watched game (A), or let it go on
  void togglePaused();
  bool youPaused() const { return youPaused_; }
  void holdFor(Hold why, bool on);
  bool held(Hold why) const { return (holds_ & static_cast<std::uint8_t>(why)) != 0; }
  bool holding() const { return youPaused_ || holds_ != 0; }

  // Your move made (sent to the table: it isn't yours again until the
  // table says); what a touch or a button on the touch panel asked for
  // (the dice thrown, a move made): whether it made a move
  void play(const Action &move);
  bool use(const BottomScreen::Outcome &outcome);
  // Your roll waits for you to throw it (when you're playing); throw it
  bool yourRollWaits() const { return latest_ && yourRollWaits(*latest_); }
  void askRoll() { rollAsked_ = true; }

  // The console being passed to another person (pass-and-play): the touch
  // panel shows no one's cards ("Pass to Lee", PassScreen) until they take
  // it (a touch, or A), then the game as they see it. Whom it's passed to
  // (-1: no one)
  bool passing() const { return latest_ && latest_->passTo >= 0; }
  int passingTo() const { return latest_ ? latest_->passTo : -1; }
  void takeConsole();

  // Someone's won: their ships fly round above the board, until it's over
  void celebrate(const State &state);
  bool celebrating() const { return celebration_.has_value(); }
  bool celebrationOver() const;
  void endCelebration() { celebration_.reset(); }

  // What's drawn over the board now
  OverBoard overBoard() const;
  // The shows the game waits on playing: the dice, the pieces moving, a
  // discovery, a home's pay (not while it waits for the game), cards
  // flying, a card played, the cards dealt, who goes first
  bool showsPlaying() const;
  // Whether a choice the rules ask of you waits to open on the touch panel
  // (the resource picker, the cards to keep): until what brings it has
  // shown it (a find's words in, a home's die landed on its star, the
  // cards dealt turned over) and nothing else plays over the board or
  // sweeps across it (the dice, the pieces, a show, a banner); and whether
  // one is due and waits so now (a person waits for it to open), or an
  // offer to you waits for its banner to be read and its trade screen to
  // come down, or a choice of resources for its banner to be read (a
  // person answers them then)
  bool choiceWaits() const;
  bool yourChoiceWaits() const;
  // Anything the stage shows moving (the shows, banners, the views
  // opening, the points' outline, scores popping, your hand)
  bool moving() const;
  bool piecesMoving() const { return gameNow() - motionStarted_ < closeUp_.boardMoving(); }
  // Whether the touch panel needs drawing again since the last asked
  bool takeTouchChanged();
  // How each show stands now (ShowLog)
  std::array<ShowSeen, kShowKinds> seen() const;

  // For drawing
  const std::optional<TableSnapshot> &latest() const { return latest_; }
  bool playing() const { return playing_; }
  // The person holding the console, as the screens speak to them (-1: no
  // one: watching, or the console being passed)
  int you() const { return playing_ ? you_ : -1; }
  const PlayerNames &names() const { return names_; }
  bool lookingAtBoard() const { return lookingSince_.has_value(); }
  const BoardMotion &motion() const { return motion_; }
  double motionStarted() const { return motionStarted_; }
  // How far through its flight the latest move is (BoardMotion's t: 0 to
  // 1 as it lands, and on while what landed settles), and how long since
  // it landed (negative: still to land)
  float motionThrough() const { return closeUp_.flightAt(gameNow() - motionStarted_); }
  double sinceLanded() const { return closeUp_.sinceLanded(gameNow() - motionStarted_); }
  // Each drawn frame: the show camera (CameraRig) moved on to now, at
  // the Animations setting's pace, toward the ship flying (watched close),
  // the ship you've picked, or `game`, the game's own camera; and `game`
  // as it has it (exactly `game` when it's back)
  ScratchPadd::Scene::Camera boardCamera(const ScratchPadd::Scene::Camera &game);
  const CameraRig &camera() const { return camera_; }
  const RollDice &roll() const { return roll_; }
  const ScratchPadd::Banner &banner() const { return banner_; }
  // An offer to you (or a counter to yours) arriving: the trade screen
  // coming down the touch panel after its banner's words, on the banner's
  // clock (gameNow)
  const TradeArrival &tradeArrival() const { return tradeArrival_; }
  const DiscoveryShow &discovery() const { return discovery_; }
  const SalvageShow &salvage() const { return salvage_; }
  const DealtShow &dealt() const { return dealt_; }
  const PanelShow &others() const { return others_; }
  const CardsShow &cards() const { return cards_; }
  const FirstRollShow &firstRoll() const { return firstRoll_; }
  const HomePayShow &homePay() const { return homePay_; }
  const RollPayShow &rollPay() const { return rollPay_; }
  const ScorePops &scorePops() const { return scorePops_; }
  const CardPlayShow &cardPlay() const { return cardPlay_; }
  const PickShow &pick() const { return pick_; }
  const HandShow &hand() const { return hand_; }
  const std::optional<WinCelebration> &celebration() const { return celebration_; }
  BottomScreen::Info shownInfo() const { return shownInfo_; }
  // The turn just ended, in a line (TurnLog), a while after a bot's turn
  // ends (not your own: you made it), and how far it shows (0 to 1, fading
  // in and out); nothing after kSecondsTurnLine
  struct TurnLine {
    const TurnLog::Turn *turn;
    float shown;
  };
  std::optional<TurnLine> turnLine() const;
  // The points bars' outline, easing from the last turn's row to this
  // one's (nothing once it's there)
  std::optional<float> outlineRow() const;
  // How far the HUD is shown (0 gone, 1 all there): out as a show takes the
  // stage, back as it ends or its tile or die starts back to its place
  float hudShown() const { return hud_.shown(showsNow()); }

private:
  bool startMotion(const TableSnapshot &snapshot);
  ShipCloseUp closeUpFor(const TableSnapshot &snapshot, const BoardMotion &motion) const;
  std::optional<CameraRig::Close> cameraAim();
  void startBanners(const TableSnapshot &snapshot);
  void startShows(const TableSnapshot &snapshot);
  void showGains(const TableSnapshot &snapshot);
  void followOnTouchPanel(const TableSnapshot &snapshot);
  void announceTradeAnswer();
  void noteTip(Tip tip);
  void showNextTip();
  void startPlacingBanner(const State &state);
  void startTurnBanner(const State &state);
  void noteTurnEnded(const TableSnapshot &snapshot);
  void announceFinalRound(const State &state);
  bool hudWanted() const;
  void endFirstRoll();
  // What stands in the glass of dice about to be thrown (Hooks::diceObstacles)
  std::vector<Dice::Obstacle> diceObstacles([[maybe_unused]] Thrown thrown) const {
#if defined(COSMIC_HEX_CONSOLE)
    return {}; // (a desktop's alone)
#else
    return hooks_.diceObstacles ? hooks_.diceObstacles(thrown) : std::vector<Dice::Obstacle>{};
#endif
  }
  bool yourRollWaits(const TableSnapshot &snapshot) const;
  void promptForYourRoll();
  void throwDice();
  void throwHostsDice();
  void followInfo();
  void updateStart();
  void updateRollPay();
  void updatePick();
  void updateHand();
  void updateCardPlay();
  void updateHomePay();
  void updateDiscovery();
  void updateSalvage();
  void followChoiceWaits();
  bool showsPlayingButTheDeal() const;
  void sendHold();
  void sendYourMove();
  void updateHolds();
  bool onStage(ShowKind kind) const;
  bool stageWaitsForGame() const;
  bool stageTaken() const;
  // ...or the dice are out: a banner waits for either
  bool bannerMustWait() const;
  // The dice out, or their pay still to fly or flying (the cards dealt
  // wait for them)
  bool diceOrTheirPayOut() const;
  void takeTurn(ShowKind kind);
  // What comes in after a banner's words: nothing, the trade screen down
  // the touch panel (an offer to you: TradeArrival), or your turn's figure
  // on the instrument (its sound)
  enum class AfterWords : std::uint8_t { Nothing, Trade, YourTurn };
  void showBanner(const std::string &title, const std::string &note,
                  ScratchPadd::Scene::Colour colour, AfterWords after = AfterWords::Nothing,
                  bool forChoice = false);
  // The banner's words just placed on its band (started, or after the one
  // sweeping): what comes in after them timed from them
  void afterWords(AfterWords after);
  // The person holding the console now, from a new state (it's passed
  // round): the names and the touch panel told, any view the last opened
  // closed
  void followHolder(const TableSnapshot &snapshot);
  void log();
  // A moment's sound at once (the shows' own, from `show`)
  void sound(SoundMoment moment, SoundAsked asked = {});
  void soundShows();
  void soundDice(bool wasRolling);

  Hooks hooks_;
  BottomScreen *bottomScreen_ = nullptr;
  ShowLog *log_ = nullptr;
  GameSounds *sounds_ = nullptr;
  // The shows that mark their sounds on their clocks, each followed
  SoundTimeline flightSounds_{ShowKind::CardFlights}, cardPlaySounds_{ShowKind::CardPlay},
      dealtSounds_{ShowKind::Dealt}, bannerSounds_{ShowKind::Banner},
      piecesSounds_{ShowKind::Pieces}, discoverySounds_{ShowKind::Discovery},
      homePaySounds_{ShowKind::HomePay};
  // ...and the points and badges popping in on the HUD (ScorePops: not a
  // show in the log)
  SoundTimeline scoreSounds_{std::nullopt};
  // Every timeline's marks for the frame, one after another (soundShows),
  // in the one vector: kept, so once it has grown a frame allocates nothing
  // (the DS's heap breaks up: README, Performance on the DS)
  std::vector<SoundMark> marks_;
  // When your turn's banner's words come in (the game's clock), for its
  // figure on the instrument
  std::optional<double> yourTurnAt_;
  RealClock::time_point now_, lastFrame_;
  Animations animations_ = Animations::Full;
  Bots bots_ = Bots::Normal;
  bool inGame_ = true;
  // The clocks at the settings' pace for whose turn it is (`turn`: a
  // bot's, at the Bots setting's too)
  void pace(int turn);
  int pacedTurn_ = 0;
  bool botsTurn_ = false; // (the turn paced: a bot's, its shows' sounds softer if quieter)

  // The game as last sent, and how it's shown moving, on the game's own
  // time (Gregory 8.4: it stops while the game is held)
  std::optional<TableSnapshot> latest_;
  bool playing_ = false;
  int you_ = -1;        // (the snapshot's viewer: the person holding the console)
  bool taking_ = false; // (the console taken, the table told: till its next state)
  PlayerNames names_;
  BoardMotion motion_;
  ScratchPadd::GameClock gameClock_, showClock_;
  double motionStarted_ = -1e9;
  ShipCloseUp closeUp_; // (how the latest move is shown)
  CloseUps closeUps_ = CloseUps::Everyone;
  // The show camera: its own clock (real seconds at the Animations
  // setting's pace, as it's stepped), when it was last stepped, a ship you
  // picked, and the ship it stays close to after it lands until when
  CameraRig camera_;
  double cameraClock_ = 0;
  RealClock::time_point cameraStepped_;
  std::optional<ScratchPadd::Scene::Vector3> picked_;
  ScratchPadd::Scene::Vector3 heldAt_{};
  double heldUntil_ = -1;
  // The roll's physics dice, and the table's seed last thrown
  RollDice roll_;
  std::uint64_t thrownSeed_ = 0;
  bool rollAsked_ = false; // (you've said to throw the dice: Roll or A)
  // A roll the host threw (a game between devices: TableSnapshot::hostRolls),
  // its dice still to throw here, landing on it
  std::optional<std::pair<int, int>> hostRoll_;
  std::optional<Action> moveWaiting_; // (your move, sent once the pieces have landed)
  bool rollPrompted_ = false;         // (the banner says ROLL THE DICE, until you do)
  // The start: the board coming down, then looked at a moment
  bool comingDown_ = false;
  std::optional<RealClock::time_point> lookingSince_;

  // The turn banner, and the choice its banner was for
  ScratchPadd::Banner banner_;
  // The banners waiting their turn, in order: for the stage (a show over the
  // board has it, or the dice are out), or for the banner before to have
  // gone and a moment after it (kSecondsBetweenBanners); whether the trade
  // screen comes down after one, and whether it asks your choice of a
  // resource (gone once it's made)
  struct WaitingBanner {
    std::string title, note;
    ScratchPadd::Scene::Colour colour;
    AfterWords after = AfterWords::Nothing;
    bool forChoice = false;
  };
  std::vector<WaitingBanner> bannersWaiting_;
  double bannerFreeAt_ = -1e9; // (the game's clock: the last banner gone, and the gap after)
  void startWaitingBanner();
  void bannerHurried(); // (B or a choice made it go: the next after the gap from now)
  std::optional<Pickers::ResourceChoice> bannerFor_;
  // The choice just answered, until the game has moved on: a state the
  // table sent before it took the answer opens it again for a frame, and
  // its banner came back for that frame
  std::optional<Pickers::ResourceChoice> answered_;
  bool placingBannerAfterDeal_ = false; // (the start's placing: after the hands' deal)
  TradeArrival tradeArrival_;           // (an offer to you: its banner, then the trade screen)
  // The views you open (Show resources, another player's panel)
  BottomScreen::Info shownInfo_ = BottomScreen::Info::None;
  int othersShown_ = -1; // (the other player last shown: which way the carousel turns)
  CardsShow cards_;
  PanelShow others_{kSecondsPanel};
  std::optional<double> outlineMovedAt_; // (the turn's outline moving: since)
  int outlineFrom_ = 0;
  Fading hud_{kSecondsHudFade}; // (the HUD: out while a show has the stage)
  // What shows over the board for a while, each on the shows' clock
  DiscoveryShow discovery_;
  SalvageShow salvage_; // (salvage's cards over its find, then off)
  DealtShow dealt_;
  FirstRollShow firstRoll_;
  HomePayShow homePay_;
  RollPayShow rollPay_;
  ScorePops scorePops_;
  CardPlayShow cardPlay_;
  PickShow pick_;
  HandShow hand_;
  std::optional<WinCelebration> celebration_;
  // The last turn told in a line (turnLine), since when (the game's clock),
  // and the turns ended as last seen
  std::optional<TurnLog::Turn> turnLine_;
  double turnLineAt_ = 0;
  int turnsSeen_ = 0;

  // The first-time tips: the card's, the one showing, those waiting
  Tips tips_;
  std::optional<Tip> tip_;
  // Since when your turn after the roll has been idle (none: it isn't)
  std::optional<RealClock::time_point> idleSince_;
  void followIdleHint();
  std::vector<Tip> tipsWaiting_;

  std::uint8_t holds_ = 0;
  bool youPaused_ = false;
  bool touchChanged_ = true;
};

} // namespace CosmicHex::Handheld
