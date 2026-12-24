// TopViewsDrawing.hpp - what every view over the board (TopViews.hpp)
// draws with: flat pictures at the shows' depth, the board dimmed behind a
// show, a card's face and a card turning over or flying to its player.
// TopViews.cpp has them; the views' own files (TopViews*.cpp) use them.
#pragma once

#include <CosmicHex/Art.hpp>
#include <CosmicHex/Handheld/DesignScale.hpp>
#include <CosmicHex/Handheld/Palette.hpp>
#include <CosmicHex/Handheld/ScreenPictures.hpp>
#include <CosmicHex/Handheld/TextMeasure.hpp>
#include <CosmicHex/Handheld/TopViews.hpp>

#include <ScratchPadd/Scene/Scene.hpp>

#include <cstdint>
#include <limits>
#include <optional>
#include <string_view>

namespace CosmicHex::Handheld::TopViewsDrawing {

// Words fading in, never just appearing (Palette's)
using Palette::fadedIn;

// The largest scale from `largest` down to `smallest`, in four steps, that
// `text` fits `width` at as drawn (its letters' spacing included), as
// `measure` measures it, its line no taller than `height`; `smallest` if
// none does
float scaleToFit(std::string_view text, float width, float largest, float smallest,
                 TextMeasure measure = {}, float height = std::numeric_limits<float>::max());

// How much nearer than usual the shows are drawn, and as much smaller, so
// they look the same: in front of the board however near a desktop's player
// looks at it (1 but for ViewControl's own near plane)
float nearness(const ScratchPadd::Scene::Camera &camera);
// Where a flat picture of a show goes: onScreenAt, its distance and its
// layers' steps (CardFace::kLayerStep) as near as the shows are
ScratchPadd::Scene::Transform showAt(const TopFrame &f, float x, float y, float w, float h,
                                     float distance);

// A flat picture covering screen pixels (x, y) to (x + w, y + h)
void picture(const TopFrame &f, ScratchPadd::Scene::Mesh square,
             ScratchPadd::Scene::Texture texture, float x, float y, float w, float h,
             float distance = kPictureDistance);
// A dark, see-through backdrop over the whole screen (in 3D, behind the
// pictures: the overlay's shapes would cover them), `top` down
void backdrop(const TopFrame &f, float top, ScratchPadd::Scene::Colour colour, float alpha,
              float distance = kPictureDistance * 1.2f);

// The board dimmed behind a show, `share` of the way (0 to 1) as the show
// comes and goes: behind its cards, or behind a piece facing you (its
// FacingDepths), and in front of the whole board; a little further than
// another player's panel, which can come down as Show resources goes (at
// one depth a DS draws only the first of them)
void dimBoard(const TopFrame &f, float share, float distance = kPictureDistance * 1.21f);

// Whether the shows have all of the screen: laid out as on a console's
// (showsAsOnAConsole), or on a desktop's board no bigger than a 3DS's screen
bool showsHaveTheWholeScreen(StageLayout stage, float width, float height);

// The scale of a moment's show's sizes, a DS's scaled (TopFrame::k), in
// its grown show area (grownShowArea): as much bigger on a desktop's wide
// board as it is; elsewhere the frame's k
float showK(const TopFrame &f);

// How many times bigger a desktop's grown show area is than its show area
// (grownShowArea over showArea): what the shows sized in a DS's pixels
// rather than by their area (Show resources' cards, their words at scale 1)
// grow by; 1 on a console and where the area doesn't grow
float showGrowth(StageLayout stage, float width, float height);

// How much smaller than its own size a show's 3D piece facing you (a
// discovered tile, the home die) is drawn: its grown show area's height
// over the screen's (grownShowArea; 1 on a console), so it stays as near
// the camera as on a console, it and its backdrop in front of the board
float facingShrink(StageLayout stage, float width, float height);
// ...going from its own size to `to` of it, `share` of its way (0 to 1)
ScratchPadd::Scene::Transform shrunk(float to, float share);

// How a card's face is drawn (cardFace)
struct CardLook {
  float turned = 1; // (over from its back: CardFace::turnOf; 1, face up)
  float title = 1;  // (its title on its band fading in, 0 to 1; 0, none)
  float words = 0;  // (what it does, under its art, fading in; 0, none)
  std::optional<ScratchPadd::Scene::Colour> titleInk; // (else its band's: CardFace::titleInkOf)
  float wordsK = 0; // (the k its words are sized by, as big as the show's: showK; 0, the frame's)
  std::uint8_t alpha = 31;
  float distance = kPictureDistance;
};

// A card's face, `w` wide (CardFace::heightOf tall) with its top left at
// (x, y), the one way every view draws a card (CardFace): its layers in one
// draw, its icon over them, and once it's flat the overlay's words: its
// short title on its band, as large as fits the band; what it does under
// its art, as many lines as fit
void cardFace(const TopFrame &f, Art::Card card, float x, float y, float w,
              const CardLook &look = {});

// A card turning over (CardFace::turnOf: `turned` 0 its back, 1 its face),
// `w` wide with its top left at (x, y): its back (`back`, the whole
// card's picture) narrowing to its edge, then its face widening, as
// `look` has it once it's over. Every card turned over on the top screen
// is drawn by it
void turningCard(const TopFrame &f, Art::Card card, Art::CardBack back, float x, float y, float w,
                 float turned, const CardLook &look = {});

// What a card or a find gives (a caption: "+1 Food", "Food on 6"), its
// letters' middle at (x, y), `shown` of the way in (0 to 1): on a
// desktop's board white, on a dark band just round its letters
// (kCaptionBacking), so it reads over whatever bright tile is under it; on
// a console's screen and the two screens' layout in `consoleColour`, as it
// was drawn there
inline constexpr ScratchPadd::Scene::Colour kCaptionWords{255, 255, 255};
void caption(const TopFrame &f, float x, float y, std::string_view text,
             ScratchPadd::Scene::Colour consoleColour, float shown, float scale);

// While a player chooses resources: what the screen says
std::string_view choiceWords(bool yours);

// A resource card shown big, then flown to its player (a home's pay,
// salvage): it grows out of `from` up to `held` (its middle; a pop:
// Settle), `width` wide when full size, its name on its band once it is;
// then winds up and goes off along an arc bowing by `bow` to `to`
// (CardPlaces), shrinking
struct FlyingCard {
  Resource resource{};
  float width = 0;
  ScreenPoint from, held, to, bow;
  float grown = 0, turned = 1, away = 0, words = 0; // (each 0 to 1, through time)
  float wordsK = 0;                                 // (its name's k: CardLook::wordsK)
};
void flyingCard(const TopFrame &f, const FlyingCard &card);
// How a card's flight off to its player bows: down to your hand below, a
// swing out and up; up to a bot's row of the points bars, out sideways
ScreenPoint flightBow(bool toYourHand, float k);

} // namespace CosmicHex::Handheld::TopViewsDrawing
