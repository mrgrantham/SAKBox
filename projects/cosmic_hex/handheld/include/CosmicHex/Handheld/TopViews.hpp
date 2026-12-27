// TopViews.hpp - drawing what the top screen shows over the board for a
// while (TopShows.hpp's shows): a discovered tile, the two cards dealt,
// another player's panel, who goes first. Each draws into a TopFrame: the
// renderer, its overlay and camera, the screen's size and layout
// (StageLayout), the pictures loaded once (TopPictures) and the players'
// names. Every card is drawn one way (TopViewsDrawing.hpp's cardFace:
// CardFace's layers, its icon, its words). The views are in TopViews*.cpp,
// a file for each show or two.
//
//   TopFrame frame{renderer, overlay, camera, 256, 192, StageLayout::Console,
//                  pictures, names, now};
//   drawDiscovery(frame, discovery, closeUpFace);
//
// The board itself and the HUD are the app's. Pictures over the board are
// flat squares just in front of the camera (ScreenPictures.hpp), so the
// overlay's words (always on top) go over them.
#pragma once

#include <CosmicHex/Art.hpp>
#include <CosmicHex/Handheld/CardChoices.hpp>
#include <CosmicHex/Handheld/DesignScale.hpp>
#include <CosmicHex/Handheld/DiceExits.hpp>
#include <CosmicHex/Handheld/OtherPlayers.hpp>
#include <CosmicHex/Handheld/Palette.hpp>
#include <CosmicHex/Handheld/Platform.hpp>
#include <CosmicHex/Handheld/PlayerNames.hpp>
#include <CosmicHex/Handheld/RollDice.hpp>
#include <CosmicHex/Handheld/TextMeasure.hpp>
#include <CosmicHex/Handheld/TopShows.hpp>

#include <ScratchPadd/PictureSlot/PictureSlot.hpp>
#include <ScratchPadd/Scene/LineStack.hpp>
#include <ScratchPadd/Scene/Overlay.hpp>
#include <ScratchPadd/Scene/Scene.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace CosmicHex::Handheld {

// The pictures the views draw with, loaded once by the app
struct TopPictures {
  ScratchPadd::Scene::Mesh hexTile, numberChip, column, hexRing; // (the board's own pieces)
  ScratchPadd::Scene::Mesh die, homeDie;                         // (the dice's, DicePieces)
  // Flat squares, each with its pictures' texture corners (ScreenPictures)
  ScratchPadd::Scene::Mesh pictureSquare, backSquare;
  std::array<ScratchPadd::Scene::Texture, Art::kFaces> faces{};
  std::array<ScratchPadd::Scene::Texture, Art::kHighestChip + 1> chips{}; // (by number)
  // The cards, in layers (CardFace): each card's layers, one mesh; the
  // rounded rectangles they're cut from, one small texture; and each card's
  // icon, its only picture, with the square it's drawn on (its texture
  // padded to the DS's sizes: ScreenPictures' padded) (all by Art::Card,
  // resources first)
  std::array<ScratchPadd::Scene::Mesh, Art::kCards> cardLayers{};
  ScratchPadd::Scene::Texture cardShapes;
  std::array<ScratchPadd::Scene::Texture, Art::kCards> cardIcons{};
  std::array<ScratchPadd::Scene::Mesh, Art::kCards> cardIconSquares{};
  std::array<ScratchPadd::Scene::Texture, 2> backs{}; // (by Art::CardBack)
  // The piles' cards' widths (Show resources: resource cards bigger, their
  // titles on them; action cards smaller, their titles under them)
  int resourceWidth = 44, cardWidth = 32;
};

// A point on the top screen, in points from its top left
struct ScreenPoint {
  float x = 0, y = 0;
};

// Which layout the top screen is drawn in, chosen once where the screens
// are set up (the app's ScreenPadd), and given to every layout below
enum class StageLayout {
  Console,    // a DS's or a 3DS's top screen
  TwoScreens, // the Mac's two-screen layout: a console's top screen at its size
  Desktop,    // the Mac's own layout: the board is the window, the panels docked
};
// Whether the shows over the board are laid out as on a console's screen,
// all of it theirs. The Mac's two-screen layout is: its top screen is a
// 3DS's, at the 3DS's size
bool showsAsOnAConsole(StageLayout stage);

// Where the shows over the board go on a screen `width` x `height`
// (points) in layout `stage`: all of a console's (showsAsOnAConsole); on a
// desktop's board wider than a 3DS's, a 3DS's screen in its middle (no
// higher than the board), so they keep a 3DS's proportions at the UI size,
// as the HUD does (TopFrame::k). On a board narrower than a 3DS's (UI size 2
// in a small window) they fit the board, between the HUD's top rows
// (topRowsBottom) and the last move's band; a board too low for that and a
// 3DS's height gives up the room at the top. A board no bigger than a 3DS's
// screen is all theirs, as a console's
struct ShowArea {
  float x = 0, y = 0, width = 0, height = 0;
};
ShowArea showArea(StageLayout stage, float width, float height);
// Where the shows of a moment go (a discovery and its salvage, a home's
// pay, a card played, the cards dealt, the resource picker): on a desktop's
// board wider than a 3DS's, a 3DS's screen in its middle as many times
// bigger as a desktop draws what's over its board (desktopGrowth), so their
// cards and pieces grow with their words, keeping a 3DS's proportions; no
// bigger than fits between the HUD's top rows and the turn's line
// (topRowsBottom, turnLineBandTop), nor than the board's width. Elsewhere,
// and where that's no bigger, the show area itself (showArea): a console's
// screen and the two screens' layout are unchanged. Show resources,
// another player's panel, who goes first and the roll keep the show area
ShowArea grownShowArea(StageLayout stage, float width, float height);
// Where the views a player opens go (Show resources, another player's
// panel): the grown show area, lowered on a desktop's board (as far as the
// turn's line lets it) to leave the PAUSED band room above it under the
// HUD's top rows (heldBandTop), so the HUD stays while they show. Elsewhere
// grownShowArea's
ShowArea heldShowArea(StageLayout stage, float width, float height);
// The tiers of the shows' words, as scales of their area's k (its width /
// 256, a DS's sizes scaled): the moment's title (a find's name), its
// heading (who does what: "Your home pays", "Rigel discovers", "Vega
// plays", the picker's title), its labels (what a card or a find gives, a
// choice being waited for) and its hints (how to take a card, the
// picker's names). A console's are as they were drawn there; a desktop's
// keep the heading of the moment above what it heads, no smaller: a label
// is a caption of the card or find it's under, the subject
struct ShowWords {
  float title = 2, heading = 1, label = 1.5f, hint = 1;
};
ShowWords showWords(StageLayout stage);
// A desktop's: a type ramp of a body size (the labels and hints), the
// heading a step up and the title two (Apple's Human Interface Guidelines,
// Typography, macOS built-in text styles: Body 13 pt, Title 2 17 pt, Large
// Title 26 pt; Microsoft's Windows type ramp: Body 14, Body large 18,
// Title 28: a heading about 1.3 times the body, a title about twice)
inline constexpr ShowWords kDesktopShowWords{.title = 2, .heading = 1.25f, .label = 1, .hint = 1};
// Where the band saying a view holds the game (PAUSED) goes, clear of the
// cards Show resources lays out: on a desktop's board, just above the show
// area; on a console's screen, and on a desktop's board with no room
// above the show area (UI size 2 in a small window), at its top, the HUD
// giving way to it (hudGivesWayToHeldBand)
float heldBandTop(StageLayout stage, float width, float height);
// Whether the HUD fades out under Show resources on a screen `width` x
// `height`, for the PAUSED band at its top (heldBandTop)
bool hudGivesWayToHeldBand(StageLayout stage, float width, float height);
// How big a banner's band is drawn on a screen `width` x `height`
// (ScratchPadd::Banner's scale): a 3DS's at most, and on a desktop's board
// as much bigger as its words (desktopGrowth). Its band is
// Banner::heightAt(this) high, from Banner::topOn(height) (the app's
// drawBand)
float bannerScale(StageLayout stage, float width, float height);
// How far below their place in the show area the piles of resource cards
// `resourceWidth` wide stand (Show resources' and cards gained's): on a
// desktop's board, where a banner's band (bannerScale) would be over the
// tallest pile's top, that pile's top a little under the band, as far as
// the screen's foot leaves room (the turn's line and the last move are out
// while the piles show); else none (a console's screen and the two-screen
// layout as they were)
float pilesLowered(StageLayout stage, float width, float height, float resourceWidth);
// How dark the band behind a caption over a desktop's board is (what a
// card or a find gives, white on it): a little darker than the last move's
// (kBandAlpha), the caption's letters smaller
inline constexpr std::uint8_t kCaptionBandAlpha = 240;

// Where the views' big cards rest on a screen `width` x `height` (points,
// sizes for a DS's scaled by width / 256), in its show area (showArea):
// each a true card's shape (CardFace, 2:3), as big as fits beside the words
// round it, whole on the screen (the 3DS's is shorter for its width)
struct CardBox {
  float x = 0, y = 0, width = 0, height = 0;
};
// The cards dealt, card `i` of `count` side by side, over the hint
CardBox dealtCardBox(StageLayout stage, float width, float height, std::size_t i,
                     std::size_t count);
// An action card played, held in the middle under its words
CardBox playedCardBox(StageLayout stage, float width, float height);
// The resource picker's card in focus, between its title and what you
// could build
CardBox pickCardBox(StageLayout stage, float width, float height);
// A home's card, held under its die at its smallest, over what it gives (a
// bigger die's: homeDieLayout)
CardBox homePayCardBox(StageLayout stage, float width, float height);

// One frame's drawing
struct TopFrame {
  ScratchPadd::Scene::Renderer &renderer;
  ScratchPadd::Scene::Overlay &overlay;
  const ScratchPadd::Scene::Camera &camera;
  float width, height; // (the screen, in pixels: a desktop's, in its UI's units)
  StageLayout stage;   // (the layout it's drawn in: showArea)
  const TopPictures &pictures;
  const PlayerNames &names;
  double now; // (the shows' clock)
  // The screen's points to a pixel: a desktop's UI size, its overlay drawn
  // in pixels and scaled to it as the frame ends (Overlay::scaleSince)
  float uiScale = 1;
  // A banner's band is over the shows, across the middle: what they'd say
  // there ("Choosing...") waits, or the two are read through each other
  bool bannerOver = false;
  // Sizes are for a DS's screen, scaled: up to a 3DS's on wider screens, so
  // a desktop's board keeps the 3DS's proportions, its sizes in whole
  // steps of the UI size
  float k() const { return consoleCappedScale(width); }
  // Where `point` is on the screen this frame, in its pixels
  // (Renderer::toScreen, over the UI size); false if it's behind the camera
  bool toScreen(const ScratchPadd::Scene::Vector3 &point, float &x, float &y) const {
    if (!renderer.toScreen(point, x, y))
      return false;
    x /= uiScale;
    y /= uiScale;
    return true;
  }
};

// An action card's words on a card `width` wide (cardFace writes them in
// the cream under its art, Art::kCardWords): at the screen's words' scale
// (`largest`, its width over a DS's) or smaller, down to the bottom
// screen's (1), the largest at which every line fits (`whole`; else the
// smallest, its last lines left off), wrapped as drawn
struct CardWordsFit {
  float scale = 1;
  std::vector<std::string> lines;
  bool whole = false;
};
CardWordsFit cardWordsFit(Art::Card card, float width, float largest, TextMeasure measure = {});

// Where a discovery's words and its tile go on a screen `width` x `height`
// (points; in its show area, showArea, the tile in its middle), in the font
// `lineHeight` measures: who discovered it and the
// tile's name stacked down from the top, the tile facing you in the middle
// as tall as fits under them (55% of the screen at most), and what it
// gives just under the tile
struct DiscoveryLayout {
  float headingScale = 1, titleScale = 2, givesScale = 1.5f;
  ScratchPadd::Scene::LineBox heading, title, gives;
  float tileHeight = 0; // (from its top corner to its bottom one, facing you)
};
DiscoveryLayout discoveryLayout(
    StageLayout stage, float width, float height,
    ScratchPadd::Scene::LineHeight lineHeight = ScratchPadd::Scene::Overlay::lineHeight);

// How far in front of the camera a piece faces you, and its dim backdrop:
// always behind the piece and in front of the board, so it dims all the
// board and never the piece
struct FacingDepths {
  float piece = 0, backdrop = 0;
};
// ...a discovered tile's (its corners `tileRadius` from its middle,
// `tileShare` of the screen's height, seen through a vertical `fieldOfView`
// in degrees)
FacingDepths discoveryDepths(float tileShare, float fieldOfView, float tileRadius = 1);

// A discovered tile's number token written sharp over its chip while it
// faces you (the chip's picture's digits and dots blur, magnified), for a
// chip `across` wide on the screen, each part from the chip's middle in
// the screen's units: a disc of the chip's cream over its picture's marks,
// inside its rim (make_number_chips.py's chip), then the digits and a dot
// for each way two dice make the number, all of them inside the disc. The
// digits as the picture has them (high on the chip, 72% of its radius
// tall, in whole scales), smaller or lower if their corners would cross
// the rim; the dots on the picture's row, closer if it would. None of it
// (shown false, the picture's own marks left) where they don't all fit at
// the font's smallest size
struct TokenMarks {
  bool shown = false;
  float cream = 0; // the disc's radius
  int discSides = 24;
  float digitsScale = 1;
  ScratchPadd::Scene::Overlay::Ink digits; // where their ink is
  int dots = 0;
  float dotSize = 0, dotSpacing = 0, dotsY = 0; // (dotsY: the row's middle, down)
  // Dot `i`'s middle across (0 the leftmost)
  float dotX(int i) const {
    return (static_cast<float>(i) - static_cast<float>(dots - 1) / 2) * dotSpacing;
  }
};
TokenMarks tokenMarks(int number, float across);

// A discovered tile flying up from the board, turned over and set back
// (its face from `closeUp` when that holds it, and its back from
// `closeUpBack`: PictureSlot ids, the faces), its words placed by
// discoveryLayout and dimmed by `wordsDim` (0 to 1: salvage's cards over
// them, SalvageShow::dim)
void drawDiscovery(const TopFrame &frame, const DiscoveryShow &show,
                   const ScratchPadd::PictureSlot &closeUp,
                   const ScratchPadd::PictureSlot &closeUpBack, float wordsDim = 0);

// Salvage's cards' width on a screen `width` x `height` (a DS's
// kSalvageCardWidth at most, scaled by its show area's width: showArea;
// 2:3 between the find's name and what it gives: discoveryLayout), and
// where their middles go: `cards` side by side over the find's tile,
// centred
inline constexpr float kSalvageCardWidth = 64;
float salvageCardWidth(
    StageLayout stage, float width, float height,
    ScratchPadd::Scene::LineHeight lineHeight = ScratchPadd::Scene::Overlay::lineHeight);
std::vector<ScreenPoint> salvageCardMiddles(
    StageLayout stage, float width, float height, int cards,
    ScratchPadd::Scene::LineHeight lineHeight = ScratchPadd::Scene::Overlay::lineHeight);
// Salvage (SalvageShow) over its find: "Choosing..." (yours: "Your choice:
// below") until a card's picked; each card up from below into its place,
// then off to its player (CardPlaces; `you`: the player whose hand is
// below, -1 watching), drawn as every card is (CardFace, 2:3)
void drawSalvage(const TopFrame &frame, const SalvageShow &show, const State &state, int you);
// The two cards dealt, thrown in and turned, the one `chosen` below
// outlined
void drawDealtCards(const TopFrame &frame, const DealtShow &show, int chosen);
// Where Show resources puts a player's action cards (their `contracts`) on a
// screen `width` x `height` (points), the cards at most `largestCard`
// wide, over piles of resource cards `resourceWidth` wide, in the font
// `measure` measures: across the top of the show area (showArea), each
// card's short title under it, as big as fits above the tallest pile's
// place in the show area (pilesTop is where it stands: lower under a
// banner's band on a desktop's board, pilesLowered): one card for each
// kind held, how many on it past one; the titles on two lines, taking
// turns, where one line won't hold them apart. On a console's
// screen, under the PAUSED band at its top (heldBandTop); on a desktop's
// board, under its HUD's top rows and the band above the show area, with
// more room round the titles for the band they're on
struct HeldCardsLayout {
  struct Card {
    Art::Card card;
    int count = 1;     // (how many of it the card stands for)
    float left = 0;    // (the card's left; its top is the layout's)
    ScreenPoint title; // (the middle of its short title's line)
  };
  float top = 0, cardWidth = 0, cardHeight = 0;
  float pilesTop = 0;   // (the tallest pile's top)
  float titleScale = 1; // (the titles' and counts' scale: showGrowth)
  std::vector<Card> cards;
};
HeldCardsLayout heldCardsLayout(const std::vector<int> &contracts, StageLayout stage, float width,
                                float height, float largestCard, float resourceWidth,
                                TextMeasure measure = {});
// Show resources: `player`'s resources as piles along the bottom of the
// show area (showArea; a card for each, five at most, a count past five),
// their action cards across its top (heldCardsLayout), each card coming in
// as `show` has it, the board dimmed behind them. Says how far they're in
// (0 to 1: in with the first card, out with the last), for the HUD to give
// way on a console
float drawResources(const TopFrame &frame, const Player &player, const CardsShow &show);
// Where another player's panel puts what it shows on a screen `width` x
// `height` (points from the panel's top), worked out from the screen's
// size and the font's lines the same way on every screen: `name` and
// their points down the left; their resource and action cards face down
// in two columns beside them, fanned, six a row, a second row under the
// first past six; their badges and pieces under the cards; their planets,
// the label beside the first row; their Charters along the bottom. The
// words, the pieces and the planets keep their size; the cards take the
// room left between the header and the pieces (as big as a DS's 36 at
// most), and a row fans out when it's short, closing up as it fills.
struct OtherPlayerLayout {
  static constexpr int kCardsARow = 6, kCardsShown = 12, kPlanetRows = 2;
  float textScale = 1, nameScale = 1.5f, labelScale = 1, chartersScale = 1;
  float unit = 1;   // (a DS's point for shapes and room: the screen's scale both ways)
  float margin = 0; // (the panel's lines in from the screen's edges)
  float frameTop = 0, frameBottom = 0; // (the panel's two lines)
  float left = 0, right = 0;           // (what's on it, across)
  ScratchPadd::Scene::LineBox name, points;
  // The cards: each column's left, the room each has across, the labels'
  // line over them, the first row's top, a card's size and the rows' step
  float resourcesX = 0, actionsX = 0, columnWidth = 0;
  std::string resourcesLabel, actionsLabel; // ("RESOURCES 9"; a shorter word where that won't fit)
  ScratchPadd::Scene::LineBox cardLabels;
  float cardsTop = 0, cardWidth = 0, cardHeight = 0, rowStep = 0;
  int cardRows = 1;
  float cardsBottom() const;
  // How far apart a row of `inRow` cards fans: wide when there are few,
  // closer as it fills, never past the column
  float fanStep(int inRow) const;
  // The pieces: each group's left (badges, ships, stations, colonies), the
  // icons' middle and half their height, a count's line on them, the
  // groups' names under them
  std::array<float, 4> piecesX{};
  float piecesMiddle = 0, pieceHalf = 0;
  ScratchPadd::Scene::LineBox pieceCounts, pieceNames;
  // The planets: their label (on the first row), the first hexagon's
  // middle, the hexagons' corner radius and steps, how many a row and
  // how many show (past what fits, the last place says how many more)
  ScratchPadd::Scene::LineBox planetsLabel;
  float planetsX = 0, planetsY = 0, planetRadius = 0, planetStep = 0, planetRowStep = 0;
  int planetsARow = 1, planetsShown = 0;
  float planetsBottom() const;
  // The Charters' lines (chartersLine, fitted across; on more lines, each
  // name whole, where it won't fit even at the smallest) and their box
  // (none: an empty box at the bottom)
  std::vector<std::string> chartersLines;
  ScratchPadd::Scene::LineBox charters;
};
OtherPlayerLayout otherPlayerLayout(const PlayerView &view, std::string_view name, float width,
                                    float height, TextMeasure measure = {});
// "Charters: Occupier, Deep-space Relay" for the Charters a player has
// revealed, each by its own name (charterNameOf: its title after
// "Charter: "); empty for none
std::string_view charterNameOf(Art::Card card);
std::string chartersLine(const PlayerView &view);

// What everyone can see of a player, on a panel sliding down from the top
// (`across`: how far it's slid sideways, in screen widths: the carousel),
// laid out by otherPlayerLayout in the screen's show area (showArea), the
// backdrop behind it over the whole screen
void drawOtherPlayer(const TopFrame &frame, const PlayerView &view, float down, float across = 0);
// An action card played or a Charter revealed (CardPlayShow): rising from
// its player, turning over, held big to be read, then away
void drawCardPlay(const TopFrame &f, const CardPlayShow &show, const State &state, int you);

// The board dimmed behind what's over it, as the shows dim it: a desktop's
// results over its middle (ConsoleScreens::touchOverStage)
void drawDimmedBoard(const TopFrame &f);

// Choosing a resource (PickShow): the card in focus big, sliding in as the
// picker's focus moves, `title` over it ("Your home pays 1"); under it what
// you could build, each dimmed when even with this card you couldn't
// (`held`: your resources now; `settings`: the costs)
void drawPick(const TopFrame &f, const PickShow &show, std::string_view title,
              const Resources &held, const Settings &settings, ScratchPadd::Scene::Colour yours);

// Cards gained (HandShow): your piles, `held` (the new cards counted in),
// rising into view, the new ones dropping into the backs of their piles
void drawGained(const TopFrame &f, const Resources &held, const HandShow &show);

// A roll's dice on the glass (RollDice) and, once they've settled and been
// read, leaving: pulled under the roll's badge and warped up into it
// (RollExit), its number coming as they arrive
void drawRoll(const TopFrame &f, const RollDice &dice);
// A roll's two dice on `floor` (a console's glass, a desktop's table:
// DiceTray's units), resting or leaving for the badge at `badge` (pulled
// under it by a tractor beam, drawn in the overlay under it, and warped up
// into it as streaks of light), outlined as the pieces are if `outlined`;
// where each one's shadow goes, and its size (times its own, 0 none: a
// desktop's table draws them)
struct DieShadow {
  ScratchPadd::Scene::Vector3 foot;
  float size = 0;
};
std::array<DieShadow, 2> drawRollDice(const TopFrame &f, const RollDice &dice,
                                      const ScratchPadd::Scene::Transform &floor, BadgeSpot badge,
                                      bool outlined);
#if defined(COSMIC_HEX_DESKTOP)
// Where a desktop's roll comes once its dice on the table have been read, on a
// board `width` x `height` in the desktop's own layout (StageLayout::Desktop): the middle of the
// show area (showArea), wherever the dice landed, on a hexagon `radius` points from its middle to
// a corner, `grown` times a 3DS's size, words and all (a desktop's alone: a
// console's drawRoll draws it over the glass's middle)
struct RollBadge {
  float x = 0, y = 0, radius = 0, grown = 1;
};
RollBadge rollBadgeOnTable(float width, float height);
BadgeSpot badgeSpotOf(const RollBadge &badge);
// ...the roll itself, drawn there as they warp up into it
void drawRollWords(const TopFrame &f, const RollDice &dice);
#endif

// Who goes first: each player's die in the glass in their colour, their
// numbers by their names as they land, then the order by name; or, given
// `table` (a desktop's own layout: the glass laid on the board, trayOnTable),
// the dice rolled on the board itself, outlined as the pieces are, the
// words over a band at the top of the show area (showArea) rather than the
// board darkened
void drawFirstRoll(const TopFrame &frame, const FirstRoll &roll, const FirstRollShow &show,
                   const ScratchPadd::Scene::Transform *table = nullptr);
#if defined(COSMIC_HEX_DESKTOP)
// ...and how far down a desktop's board `width` x `height` that band
// reaches: its dice are rolled under it (trayUnder)
float firstRollBandBottom(float width, float height);
#endif
// What a roll pays: each card out of its planet and off along an arc to
// its owner (`you`, playing: down to the bottom screen; a bot's, or
// everyone's when watching: up to their row of the points bars)
void drawRollPay(const TopFrame &frame, const RollPayShow &show, const State &state, int you);
// A home's pay: its die, the home's tile on `state`'s board, pulled out
// of its place (left empty space, rippling as it goes) to face you, spun
// to its side for each pay; each card big, then off to its player
// (CardPlaces: yours, `yours`, down to the bottom screen; a bot's, to
// their row of the points bars); then the die set back in its place, space
// rippling where it seats
// (`dieOnBoard`: how big its die looked on the board as it left,
// homeDieAcrossOnBoard, measured by the caller then and kept for the show;
// 0: none measured)
void drawHomePay(const TopFrame &frame, const HomePayShow &show, const State &state, bool yours,
                 float dieOnBoard = 0);
// How many pixels across its sides the home die looks on a screen `height`
// pixels tall, seen by `camera`, as it leaves its home's tile at `tile`
// (risen straight up out of its place, kHomeDieRisen)
float homeDieAcrossOnBoard(const ScratchPadd::Scene::Camera &camera, float height,
                           const ScratchPadd::Scene::Vector3 &tile);
// Where the die faces you on a screen `width` x `height` in layout `stage`
// seen with a field of view `fieldOfView`, as big as `dieOnBoard` puts it
// (how big it looked on the board as it left): kHomeDieGrowth times that,
// for its sides to read bigger than on the board, and never smaller than
// its size before (a DS's 40 pixels, scaled to the show area). It grows up
// from where its foot was, then pushes its card down (smaller) as it must;
// a console's stays under its words at the top, a desktop's under the HUD's
// top rows. How big its 3D is drawn (`size`, of its own, and so how near the
// camera) keeps it and the backdrop behind it in front of the board and
// past the near plane, however big it is on the screen
inline constexpr float kHomeDieGrowth = 1.3f;
struct HomeDieLayout {
  float across = 0;         // (pixels across its sides)
  float y = 0;              // (its middle, down the screen)
  float size = 1;           // (its 3D's scale: homeDieDepths)
  float titleY = 0;         // (whose home pays: its words' middle)
  CardBox card;             // (its card, under it: homePayCardBox)
  float drawnTop = 0;       // (its top as drawn: on a desktop its near end's, homeDieNearEnd)
  float headingScale = 1;   // (whose home pays: ShowWords' heading)
  float givesScale = 1.5f;  // (what its card gives, under it: ShowWords' label)
  ScreenPoint gives;        // (...its words' middle; beside the card, their left)
  bool givesBeside = false; // (beside its card: a desktop's short board under the close-up)
};
HomeDieLayout homeDieLayout(StageLayout stage, float width, float height, float fieldOfView,
                            float dieOnBoard);
// ...and how far in front of the camera the die faces you, and the
// backdrop behind it
FacingDepths homeDieDepths(StageLayout stage, float width, float height, float fieldOfView,
                           float dieOnBoard = 0);

} // namespace CosmicHex::Handheld
