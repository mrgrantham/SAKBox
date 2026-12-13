// Palette.hpp - Cosmic Hex's colours on the consoles, each named for its
// role, so the screens use them the same way everywhere:
//
//   kAccent      turquoise: what's always there, and whose turn it is (the
//                round's hexagon, the turn's points bar, the turn banner's
//                edges, the interface's outlines)
//   kHighlight   amber: moments and choices (the roll, what's selected or
//                chosen, a hint)
//   kWords, kSoftWords, kDimWords   text, from most to least prominent
//   kSpace       the board's background
//   kBand        the dark band behind a line of words over the board or
//                the map (the last move, the touch screen's hints)
//   kScreen, kRow, kEdge   the touch panel's own screens (the choosing
//                screens, the setup, How to play): their ground, a row or
//                button on it, and its edge
//   player(p)    each player's colour: red, blue, white, yellow, each
//                readable as small words on every ground here (at least
//                4.5:1, WCAG's for small text: Palette_test)
//   inkOnBand(band)  a card title's letters on its band: dark on a light
//                band, light on a dark one
//
//   overlay.text(x, y, "ROUND", Palette::kDimWords);
//   overlay.rectangle(x, y, w, 1, Palette::withAlpha(Palette::kAccent, 128));
#pragma once

#include <CosmicHex/Rules.hpp>

#include <ScratchPadd/Scene/Types.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace CosmicHex::Handheld::Palette {

using Colour = ScratchPadd::Scene::Colour;

inline constexpr Colour kAccent{64, 224, 208};
inline constexpr Colour kHighlight{255, 214, 90};
inline constexpr Colour kWords{226, 232, 244};
inline constexpr Colour kSoftWords{200, 208, 222};
inline constexpr Colour kDimWords{138, 148, 168};
inline constexpr Colour kSpace{24, 34, 55};
inline constexpr Colour kBand{10, 15, 26};
inline constexpr Colour kScreen{16, 24, 42};
inline constexpr Colour kRow{29, 42, 69};
inline constexpr Colour kEdge{90, 107, 140};

// (red and blue lighter than they were, 235,70,70 and 70,140,245: names
// in them were below 4.5:1 on the board and the rows, the polish review's)
inline constexpr std::array<Colour, kMaxPlayers> kPlayers{
    Colour{255, 96, 96}, Colour{96, 160, 255}, Colour{245, 245, 245}, Colour{250, 200, 40}};
constexpr Colour player(int p) { return kPlayers[static_cast<std::size_t>(p) % kPlayers.size()]; }

// A card's title letters on its label band (every card view, both
// screens): dark on a light band, light on a dark one, by the band's
// luminance (Rec. 709). The user's: white titles on the pale bands were
// hard to read; Show resources' piles already wrote them dark
inline constexpr Colour kInkOnLightBand{16, 20, 30};
inline constexpr Colour kInkOnDarkBand{242, 245, 251};
constexpr Colour inkOnBand(Colour band) {
  constexpr float kLightest = 255;
  constexpr float kLightBand = 0.55f * kLightest; // (above it, a band reads as light)
  const float luminance = 0.2126f * static_cast<float>(band.r) +
                          0.7152f * static_cast<float>(band.g) +
                          0.0722f * static_cast<float>(band.b);
  return luminance > kLightBand ? kInkOnLightBand : kInkOnDarkBand;
}

// The same colour, `alpha` opaque (0 to 255)
constexpr Colour withAlpha(Colour colour, std::uint8_t alpha) {
  colour.a = alpha;
  return colour;
}

// Fading in or out, `amount` 0 (gone) to 1 (all there). A shape: see-through
// by as much. Words: see-through by as much too where the overlay's letters
// can be (the 3DS's and a desktop's); on a DS, whose text layer can't be,
// blended up from `under` (what they're over, as near as can be). Blended
// there, they darkened over the board as they went, its blue lighter than
// `under`: a HUD fading out left its numbers black for a few frames
inline constexpr Colour kFadeUnder{8, 12, 22};
#if defined(__NDS__)
inline constexpr bool kSeeThroughWords = false;
#else
inline constexpr bool kSeeThroughWords = true;
#endif
constexpr Colour faded(Colour colour, float amount) {
  colour.a =
      static_cast<std::uint8_t>(static_cast<float>(colour.a) * std::clamp(amount, 0.0f, 1.0f));
  return colour;
}
inline Colour fadedIn(Colour colour, float amount, Colour under = kFadeUnder) {
  if constexpr (kSeeThroughWords)
    return faded(colour, amount);
  const float a = std::clamp(amount, 0.0f, 1.0f);
  const auto mix = [a](std::uint8_t from, std::uint8_t to) {
    return static_cast<std::uint8_t>(std::lround(from + (to - from) * a));
  };
  return {mix(under.r, colour.r), mix(under.g, colour.g), mix(under.b, colour.b), colour.a};
}

} // namespace CosmicHex::Handheld::Palette
