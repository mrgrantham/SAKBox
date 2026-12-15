// The players' colours readable as small words on every ground they're
// written on (the polish review's: red was 4.16:1 on the board, under
// WCAG's 4.5:1 for small text, and names are small pixel letters): the
// board's space, the dark band, the touch panel's screens and their rows,
// as the consoles show them (the DS's colours have five bits each)
#include <CosmicHex/Handheld/Palette.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

using namespace CosmicHex::Handheld;

namespace {
// WCAG 2's relative luminance and contrast ratio
double luminance(Palette::Colour c) {
  const auto linear = [](std::uint8_t v) {
    const double s = v / 255.0;
    return s <= 0.03928 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4);
  };
  return 0.2126 * linear(c.r) + 0.7152 * linear(c.g) + 0.0722 * linear(c.b);
}
double contrast(Palette::Colour a, Palette::Colour b) {
  const double x = luminance(a), y = luminance(b);
  return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}
// A colour as a DS shows it: five bits a channel, spread back to eight
Palette::Colour onADS(Palette::Colour c) {
  const auto five = [](std::uint8_t v) { return static_cast<std::uint8_t>((v >> 3) * 255 / 31); };
  return {five(c.r), five(c.g), five(c.b)};
}
} // namespace

TEST(PaletteTest, EveryPlayersColourReadsOnEveryGround) {
  constexpr double kSmallText = 4.5; // (WCAG 2, AA)
  for (int p = 0; p < CosmicHex::kMaxPlayers; ++p)
    for (const Palette::Colour ground :
         {Palette::kSpace, Palette::kBand, Palette::kScreen, Palette::kRow}) {
      EXPECT_GE(contrast(Palette::player(p), ground), kSmallText) << p;
      EXPECT_GE(contrast(onADS(Palette::player(p)), onADS(ground)), kSmallText) << p;
    }
}

// Words fading where the letters can be see-through (the 3DS's, a
// desktop's, these tests'): their colour kept and their alpha going, never
// darker than they are; nothing left of them at the end
TEST(PaletteTest, WordsFadeSeeThroughNotDarker) {
  static_assert(Palette::kSeeThroughWords);
  const Palette::Colour half = Palette::fadedIn(Palette::kWords, 0.5f);
  EXPECT_EQ(half.r, Palette::kWords.r);
  EXPECT_EQ(half.g, Palette::kWords.g);
  EXPECT_EQ(half.b, Palette::kWords.b);
  EXPECT_NEAR(half.a, Palette::kWords.a / 2.0, 1);
  EXPECT_EQ(Palette::fadedIn(Palette::kWords, 0).a, 0);
  EXPECT_EQ(Palette::fadedIn(Palette::kWords, 1).a, Palette::kWords.a);
}
