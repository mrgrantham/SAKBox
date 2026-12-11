// ChoiceScreens.hpp - the bottom screen's choosing screens drawn on a
// Canvas: the build screen, the resource picker, the player picker, the
// cards screen, the keep screen, the other players' tabs and the trade
// room. Each says what a touch is on, so the app needn't know their
// layout; sizes follow the screen (256 wide on a DS, in proportion on a
// 3DS), and the screens with rows of whole cards (the trade room, the
// cards screen) are laid out from the screen's size and the font's lines
// (tradeLayout, cardsLayout), the same code on every screen.
//
//   ChoiceScreens::drawBuild(canvas, buildRows(state), chosen, icons);
//   const auto touched = ChoiceScreens::buildTouch(canvas.width(), rows.size(), x, y);
#pragma once

#include <CosmicHex/Art.hpp>
#include <CosmicHex/Handheld/BuildMenu.hpp>
#include <CosmicHex/Handheld/CardChoices.hpp>
#include <CosmicHex/Handheld/OtherPlayers.hpp>
#include <CosmicHex/Handheld/Pickers.hpp>
#include <CosmicHex/Handheld/PlayerNames.hpp>
#include <CosmicHex/Handheld/TextMeasure.hpp>
#include <CosmicHex/Handheld/TradeRoom.hpp>
#include <CosmicHex/Handheld/TurnLog.hpp>
#include <ScratchPadd/Canvas/Canvas.hpp>

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace CosmicHex::Handheld {

using ScratchPadd::Canvas; // (ScratchPadd/Canvas)

// The cards' pictures, `width` pixels wide, each a whole card in its
// layers with its icon (CardFace, as the top screen's), drawn once, when
// first needed (prepare() draws one at a time, in spare frames)
class CardSprites {
public:
  explicit CardSprites(int width);
  // Cards another width from now on (a layout's: the cards screen's for
  // how many it shows), each drawn afresh when next needed
  void resize(int width);
  // A whole card, width() x height() (CardFace::heightOf), its short title
  // in its band (dark letters on a light band) as it fits
  // (CardFace::titleToFit: cut short on a small card, or none on the
  // smallest)
  const std::vector<Canvas::Pixel> &card(Art::Card card);
  // A card's back, the same size
  const std::vector<Canvas::Pixel> &back(Art::CardBack design);
  int width() const { return width_; }
  int height() const { return height_; }
  // Draws one not yet drawn (the resources and the backs); whether they're
  // all ready
  bool prepare();
  // Every card drawn so far let go, its memory freed (each drawn afresh
  // when next needed): a screen's, once it has closed
  void release();
  // The memory its cards take now, in bytes
  std::size_t bytes() const;

private:
  int width_ = 0, height_ = 0;
  // (in the screen's own pixels, Canvas::Pixel: a DS's 16 bits, half the
  // memory, each pixel there or not)
  std::array<std::vector<Canvas::Pixel>, Art::kCards> cards_;
  std::array<std::vector<Canvas::Pixel>, 2> backs_;
};

// The resource picker's cards' width on a screen `screenWidth` wide (a
// DS's 48, five across; in proportion on a wider one)
int pickerCardWidth(int screenWidth);

// The resources' icons alone, as on their cards (CardFace::iconPixels),
// `size` pixels square, for a cost (the build screen's): each drawn once,
// when first needed (prepare() draws one at a time, in spare frames)
class ResourceIcons {
public:
  explicit ResourceIcons(int size) : size_(size) {}
  const std::vector<Canvas::Colour> &icon(Resource resource);
  int size() const { return size_; }
  bool prepare();

private:
  int size_;
  std::array<std::vector<Canvas::Colour>, kResources> icons_;
};
// A cost's icons' size on a screen `screenWidth` wide (a DS's 12)
int costIconSize(int screenWidth);

namespace ChoiceScreens {

// A place on one of these screens, in pixels from its top left
struct Box {
  float x = 0, y = 0, w = 0, h = 0;
  bool contains(int px, int py) const;
};

// Where the cards screen (and the keep screen) puts `count` whole cards
// on a screen `width` x `height`, worked out from its size and the font's
// lines: the heading's line at the top; the chosen card's words at the
// foot over the buttons (why it can't be used, its title, three lines of
// what it does); between them, the cards in as many rows as make them
// biggest (a DS's 56 wide at most), each row centred
struct CardsLayout {
  static constexpr std::size_t kMostCards = 8;
  ScratchPadd::Scene::LineBox heading;
  float wordsTop = 0; // (the chosen card's words, from here down)
  int cardWidth = 0, cardHeight = 0;
  std::vector<Box> cards; // (each card's place, up to kMostCards)
};
CardsLayout cardsLayout(int width, int height, std::size_t count, TextMeasure measure = {});

// Where the trade room puts its two rows of five whole cards on a screen
// `width` x `height`, worked out from its size and the font's lines the
// same way on every screen: the partner tabs across the top, the buttons
// at the foot and the deal on a line over them; between, what you get on
// the upper row and what you give on the lower (nearer you, as a hand is
// held), each under its label, the cards as big as fit across and down (a
// DS's 48 wide at most, the picker's). On each card: how many are in the
// deal in its art band's top right corner (under the title band, so the
// name shows), and at its foot (its art band under its icon) how many you
// hold at the left and its minus at the right
struct TradeLayout {
  ScratchPadd::Scene::LineBox getLabel, giveLabel, deal;
  float getTop = 0, giveTop = 0; // (each row's cards' top)
  float left = 0, step = 0;      // (the first card's left; from one card's left to the next's)
  int cardWidth = 0, cardHeight = 0;
  float textScale = 1;
  Box card(float rowTop, int resource) const;
  Box count(float rowTop, int resource) const; // (its badge)
  Box minus(float rowTop, int resource) const;
  Box held(float rowTop, int resource) const; // (where "of 4" goes)
};
TradeLayout tradeLayout(int width, int height, TextMeasure measure = {});

// A touch on one of these screens: a row or a card or a player (its
// index), or the bottom buttons (found from the screen's width alone: the
// layouts scale with it)
struct Touch {
  enum class What { Item, Back, Confirm } what;
  int item = -1;
  int card = -1; // (the player picker: which of their cards)
};

// The screens' own buttons at their foot, on ScratchPadd's Buttons (their
// ids there): Back, the green one that goes ahead (Build, Take, Steal,
// Play, Keep, Trade, Offer, Accept) and the trade room's Decline. The green
// one, when it's ready, has the D-pad's focus: A presses it
enum class ActionButton { Back, Confirm, Decline };

// The action button last pressed and when, and the time now (seconds, the
// app's clock): it glows and sinks a moment (Buttons::Panel::press). The
// app keeps it; without one, nothing shows pressed
struct Press {
  std::optional<ActionButton> button;
  double at = 0, now = 0;
  // Whether it still shows: draw again meanwhile
  bool showing() const;
};

// Where a build row's parts go on a screen `width` wide: its name, its
// cost (an icon for each resource it takes, in the resources' order), and
// what it gives at the right, on its first line; its note under them
struct BuildRowLayout {
  Box row, name;
  std::vector<Box> cost;
  Box gives, note;
};
BuildRowLayout buildRowLayout(int width, std::size_t index, const BuildRow &row,
                              TextMeasure measure = {});

// The build screen: a row each (Ship, Station, Colony, Card) with its cost
// as the resources' icons (`icons`), each one you lack dimmed and
// underlined in red, what it gives, its note in red when it can't be
// built, `chosen` outlined; Back, and Build when the chosen row can be built
void drawBuild(Canvas &canvas, const std::vector<BuildRow> &rows, int chosen, ResourceIcons &icons,
               const Press &press = {});
std::optional<Touch> buildTouch(int width, std::size_t rows, int x, int y);

// How far each of the resource picker's cards has risen into its place,
// by resource (0 below the screen, 1 in place): as it opens they come up
// one after another (BottomScreen times them)
using CardsIn = std::array<float, kResources>;
inline constexpr CardsIn kCardsInPlace{1, 1, 1, 1, 1};

// The resource picker: the five resource cards with how many you hold
// under each, those picked outlined (a resource picked twice, twice);
// Take once enough are picked, Back when it can be left
// (`focus`: the D-pad's card, underlined; -1 for none; `in`: each card's
// way up into its place)
void drawResources(Canvas &canvas, const Pickers::ResourceChoice &choice,
                   const std::vector<Resource> &picked, const Resources &held, bool canGoBack,
                   CardSprites &cards, int focus = -1, const Press &press = {},
                   const CardsIn &in = kCardsInPlace);
std::optional<Touch> resourcesTouch(int width, int x, int y);

// The player picker: a row for each player the rules allow, their name
// (`names`, as the tabs have it) in their colour and their cards face down;
// the card tapped slides up (round 101, the user's: for the feel of
// picking one; which resource it is stays the rules' draw) and Steal shows
void drawPlayers(Canvas &canvas, const Pickers::PlayerChoice &choice, const PlayerNames &names,
                 int chosen, int chosenCard, Art::CardBack backs, CardSprites &cards,
                 const Press &press = {});
std::optional<Touch> playersTouch(int width, std::size_t players, int x, int y);

// The cards screen: your action cards and Charters as whole cards
// (cardsLayout; `sprites` resized to its cards), `chosen` outlined; under
// them its title and what it does (or why it can't be used now, in red);
// Back, and Play (Reveal for a Charter) when the chosen one can be used
void drawCards(Canvas &canvas, const std::vector<HeldCard> &cards, int chosen, CardSprites &sprites,
               const Press &press = {});
std::optional<Touch> cardsTouch(int width, int height, std::size_t cards, int x, int y);

// After buying: the two cards dealt, side by side (cardsLayout), `chosen`
// outlined, its words under them; Keep once one is chosen (no Back: one
// must be kept)
void drawKeep(Canvas &canvas, const KeepChoice &choice, int chosen, CardSprites &sprites,
              const Press &press = {});
std::optional<Touch> keepTouch(int width, int height, std::size_t cards, int x, int y);

// The other players' tabs: one for each, their name in their colour and
// their points, `chosen` (a player) outlined, the top screen showing them;
// Back. A touch on a tab is that player (Touch::item is the player)
void drawOthers(Canvas &canvas, const std::vector<PlayerView> &others, int chosen,
                const PlayerNames &names, const Press &press = {});
std::optional<Touch> othersTouch(int width, const std::vector<PlayerView> &others, int x, int y);

// The trade room (tradeLayout, `cards` resized to its cards): a tab for
// each partner (the bank, then the players; a closed one greyed), the
// cards to get on the upper row, your cards to give on the lower (a touch
// adds one, the minus on it takes one back; "of 4" on it is what you
// hold), Back, the deal in words, and Trade (the bank) or Offer (a player)
// when it can be made. Answering an offer: what they give and
// want, a counter's changes outlined in amber, Decline and Accept, and
// Counter (in Back's place) for an offer to you. Countering: the same
// screen as an offer, headed with whose offer, no tabs, its go button
// Counter
// The D-pad in the trade room (the user's: a trade made by the buttons
// alone): on the tabs, left and right choose the partner; down, a card on
// the row to get, then on the row to give (left and right along it, A adds
// one, B takes one back), then the buttons at the foot (left and right
// between them, A presses). Answering an offer: left and right between
// Counter, Decline and Accept. The card in focus is underlined, the button
// outlined; on the tabs, the go button is (A trades, as ever)
struct TradeFocus {
  enum class Row { Tabs, Get, Give, Buttons } row = Row::Tabs;
  int card = 0;                                // (Get, Give: the resource)
  ActionButton button = ActionButton::Confirm; // (Buttons, and answering)
};
void drawTrade(Canvas &canvas, const TradeRoom &room, CardSprites &cards, const Press &press = {},
               const TradeFocus &focus = {});
struct TradeTouch {
  enum class What { Partner, Add, Remove, Back, Confirm, Decline, Counter } what;
  int partner = 0;                              // (Partner)
  TradeRoom::Side side = TradeRoom::Side::Give; // (Add, Remove)
  Resource resource = Resource::Minerals;       // (Add, Remove)
};
std::optional<TradeTouch> tradeTouch(int width, int height, const TradeRoom &room, int x, int y);

// Where the log of turns (TurnLog's last few) puts its lines on a screen
// `width` x `height`: its heading at the top; then the turns, the latest
// first and `first` of them scrolled past, each wrapped to the screen, the
// first of its lines starting with its player's name (`who`, drawn in
// their colour), down to Back; whether there are turns earlier, below
// those shown, or later, scrolled past above
struct LogLine {
  int player = 0;
  std::string who, words; // (who: on a turn's first line only)
  float top = 0;
  bool startsTurn = false;
};
struct LogLayout {
  ScratchPadd::Scene::LineBox heading;
  std::vector<LogLine> lines;
  bool earlier = false, later = false;
};
LogLayout logLayout(int width, int height, const std::vector<TurnLog::Turn> &turns, int first,
                    TextMeasure measure = {});
// The log of turns (logLayout): a thin line between turns, "up and down
// for more" between the foot's buttons when there are more, and Back, in
// the D-pad's focus (A or B closes it). Without its foot (`withFoot`
// false): the latest turns alone, as a desktop's dock shows them open
void drawLog(Canvas &canvas, const std::vector<TurnLog::Turn> &turns, int first,
             const Press &press = {}, bool withFoot = true);
std::optional<Touch> logTouch(int width, int x, int y);

// The results once a game is won (ResultsScreen): the rows of points, each
// its words at the left (the sources, the titles together, then the total)
inline constexpr std::array<std::string_view, 6> kResultRows{"Stations", "Colonies", "Titles",
                                                             "Badges",   "Charters", "Total"};
// Where they go on a screen `width` x `height` for `players` players,
// `mostHidden` the most hidden Charters any holds: the win's line at the
// top; the names over the columns; a line for each row; then the hidden
// Charters' row, the cards as big as the room down to the foot's button
// and across a column allow; Title at the foot (FootButtons' go-ahead)
struct ResultsLayout {
  ScratchPadd::Scene::LineBox headline, names;
  std::array<ScratchPadd::Scene::LineBox, kResultRows.size()> rows;
  float headlineScale = 1;
  float labelLeft = 0, columnLeft = 0, columnWidth = 0;
  float cardsTop = 0, cardGap = 0;
  int cardWidth = 0, cardHeight = 0;
  // The middle of player `p`'s column
  float columnMiddle(int p) const {
    return columnLeft + (static_cast<float>(p) + 0.5f) * columnWidth;
  }
  // Where card `i` of the `count` player `p` holds hidden goes, the
  // cards centred in their column
  Box card(int p, int i, int count) const;
};
// (`headlineLines`: the win's line wrapped, a shared win's names being long)
ResultsLayout resultsLayout(int width, int height, int players, int mostHidden,
                            int headlineLines = 1, TextMeasure measure = {});
// The win's line as it fits across: whole and big where it fits, else at
// the rows' size, wrapped onto two lines if it must be
struct Headline {
  std::vector<std::string> lines;
  float scale = 1;
};
Headline headlineToFit(int width, std::string_view words, TextMeasure measure = {});
// What the results show: the win's line, each player's name and their
// points by row (winners' totals in amber), and each hidden Charter (whose,
// which, how far turned over: 0 its back, 1 its face)
struct ResultsLook {
  std::string headline;
  std::vector<std::string> names;
  std::vector<std::array<int, kResultRows.size()>> points;
  std::vector<bool> won;
  struct Hidden {
    int player;
    Art::Card card;
    float turned;
    bool met = false; // (its goal reached at the end, though never shown)
  };
  std::vector<Hidden> hidden;
  // The hidden Charter chosen (an index into `hidden`; -1 none): outlined,
  // and once face up, its name and whether it was met in a line at the
  // foot, its holder's name first ("Atlas: Occupier, not met"), as on a
  // DS the cards are too small to read (the polish review's)
  int chosen = -1;
  bool focused = false; // (the D-pad's on Title)
};
// A hidden Charter in words: its name, and whether it was met ("Occupier",
// ", not met"), drawn after its holder's name and ": "
struct HiddenWords {
  std::string_view name, met;
};
HiddenWords hiddenWords(const ResultsLook::Hidden &hidden);
void drawResults(Canvas &canvas, const ResultsLook &look, CardSprites &cards,
                 const Press &press = {});

} // namespace ChoiceScreens

} // namespace CosmicHex::Handheld
