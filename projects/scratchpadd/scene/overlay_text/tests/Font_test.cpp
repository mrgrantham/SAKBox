// The overlay's fonts' data (make_fonts.py's), measured and laid out
#include <ScratchPadd/Scene/Font.hpp>

#include <gtest/gtest.h>

#include <cmath>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace ScratchPadd::Scene;

namespace {
const Font &kSilkscreen = Font::silkscreen();
const Font &kOrbitron = Font::orbitron();
const Font &kOrbitronDesktop = Font::orbitronDesktop();

std::string everyCharacter() {
  std::string all;
  for (char c = kFirstCharacter; c <= kLastCharacter; ++c)
    all += c;
  return all;
}
} // namespace

// Silkscreen has every printable character, each moving the pen, every one
// but the space with pixels, all within its advance and the line
TEST(FontTest, SilkscreenHasEveryCharacter) {
  const PixelFontData &data = *kSilkscreen.pixels();
  ASSERT_EQ(data.glyphs.size(), kCharacterCount);
  for (char c = kFirstCharacter; c <= kLastCharacter; ++c) {
    const PixelGlyph &glyph = data.glyphs[glyphIndex(c)];
    EXPECT_GT(glyph.advance, 0) << c;
    EXPECT_EQ(glyph.runCount == 0, c == ' ') << c;
    for (const PixelRun &run : data.runs.subspan(glyph.firstRun, glyph.runCount)) {
      EXPECT_GT(run.length, 0) << c;
      EXPECT_LE(run.x + run.length, glyph.advance) << c;
      EXPECT_LT(run.y, data.lineHeight) << c;
    }
  }
}

// Orbitron has every printable character at every baked size, each picture
// inside the atlas, the smallest size first: the consoles' and a desktop's
class SmoothFontTest : public testing::TestWithParam<const Font *> {};
INSTANTIATE_TEST_SUITE_P(Orbitron, SmoothFontTest, testing::Values(&kOrbitron, &kOrbitronDesktop));
TEST_P(SmoothFontTest, HasEveryCharacter) {
  const SmoothFontData &data = *GetParam()->smooth();
  ASSERT_EQ(data.advances.size(), kCharacterCount);
  ASSERT_FALSE(data.sizes.empty());
  EXPECT_EQ(data.atlas.size(), static_cast<std::size_t>(data.atlasWidth * data.atlasHeight));
  float last = 0;
  for (const BakedSize &size : data.sizes) {
    EXPECT_GT(size.scale, last);
    last = size.scale;
    ASSERT_EQ(size.glyphs.size(), kCharacterCount);
    for (char c = kFirstCharacter; c <= kLastCharacter; ++c) {
      const AtlasGlyph &g = size.glyphs[glyphIndex(c)];
      EXPECT_GT(data.advances[glyphIndex(c)], 0) << c;
      EXPECT_EQ(g.width == 0, c == ' ') << c << " at " << size.scale;
      EXPECT_LE(g.x + g.width, data.atlasWidth) << c;
      EXPECT_LE(g.y + g.height, data.atlasHeight) << c;
    }
  }
}

// The atlas's top-left 2 x 2 is solid: the overlay's shapes are drawn from it
TEST(FontTest, TheAtlasHasASolidCorner) {
  for (const Font *font : {&kSilkscreen, &kOrbitron, &kOrbitronDesktop}) {
    const FontAtlas atlas = font->atlas();
    for (int y = 0; y < 2; ++y)
      for (int x = 0; x < 2; ++x)
        EXPECT_EQ(atlas.alpha[static_cast<std::size_t>(y) * static_cast<std::size_t>(atlas.width) +
                              static_cast<std::size_t>(x)],
                  255);
  }
}

// A character a font hasn't is drawn as '?'
TEST(FontTest, OtherCharactersAreQuestionMarks) {
  EXPECT_EQ(glyphIndex('\t'), glyphIndex('?'));
  EXPECT_EQ(glyphIndex(static_cast<char>(200)), glyphIndex('?'));
  EXPECT_EQ(glyphIndex('A'), static_cast<std::size_t>('A' - ' '));
  for (const Font *font : {&kSilkscreen, &kOrbitron}) {
    EXPECT_FLOAT_EQ(font->width("a\tb"), font->width("a?b"));
    std::vector<TextPiece> other, question;
    font->layOut("\x01", 1, other);
    font->layOut("?", 1, question);
    EXPECT_EQ(other.size(), question.size());
  }
}

// Silkscreen is drawn at half multiples of its own pixels, at or below the
// scale (never wider than laid out for): 1 to 1.4 are its size, 1.5 to 1.9
// half as large again, 2 twice it; its H is 6 pixels on, 5 tall
TEST(FontTest, SilkscreenScalesByHalfPixels) {
  EXPECT_EQ(kSilkscreen.pixelHalves(1), 2);
  EXPECT_EQ(kSilkscreen.pixelHalves(1.4f), 2);
  EXPECT_EQ(kSilkscreen.pixelHalves(1.5f), 3);
  EXPECT_EQ(kSilkscreen.pixelHalves(1.9f), 3);
  EXPECT_EQ(kSilkscreen.pixelHalves(1.9999f), 4);
  EXPECT_EQ(kSilkscreen.pixelHalves(2), 4);
  EXPECT_EQ(kSilkscreen.pixelHalves(0.3f), 2);
  EXPECT_FLOAT_EQ(kSilkscreen.width("H"), 6);
  EXPECT_FLOAT_EQ(kSilkscreen.width("Hi", 1.25f), kSilkscreen.width("Hi"));
  EXPECT_FLOAT_EQ(kSilkscreen.width("Hi", 2), 2 * kSilkscreen.width("Hi"));
  EXPECT_FLOAT_EQ(kSilkscreen.lineHeight(3), 3 * kSilkscreen.lineHeight());
  const Overlay::Ink h = kSilkscreen.ink("H");
  EXPECT_FLOAT_EQ(h.height, 5);
  EXPECT_FLOAT_EQ(h.width, 4);
  // ...and its pieces are its pixels, on whole points
  std::vector<TextPiece> pieces;
  kSilkscreen.layOut("H", 2, pieces);
  for (const TextPiece &piece : pieces) {
    EXPECT_TRUE(piece.solid());
    EXPECT_EQ(static_cast<int>(piece.x) % 2, 0);
    EXPECT_FLOAT_EQ(piece.height, 2);
  }
}

// Orbitron measures in proportion to the scale, past the room between its
// letters (Font::tracking); at a baked size its letters are their
// pictures' own size, at another the nearest scaled
TEST(FontTest, OrbitronScalesSmoothly) {
  constexpr float kGaps = 4; // ("Build": five letters)
  EXPECT_FLOAT_EQ(kOrbitron.width("Build", 2) - kGaps * kOrbitron.tracking(2),
                  2 * (kOrbitron.width("Build") - kGaps * kOrbitron.tracking(1)));
  EXPECT_FLOAT_EQ(kOrbitron.lineHeight(1.5f), 1.5f * kOrbitron.lineHeight());
  std::vector<TextPiece> pieces;
  kOrbitron.layOut("H", 1.5625f, pieces);
  ASSERT_EQ(pieces.size(), 1u);
  EXPECT_FALSE(pieces[0].solid());
  EXPECT_FLOAT_EQ(pieces[0].width, pieces[0].atlasWidth);
  EXPECT_FLOAT_EQ(pieces[0].height, pieces[0].atlasHeight);
  std::vector<TextPiece> bigger;
  kOrbitron.layOut("H", 1.6f, bigger);
  EXPECT_EQ(bigger[0].atlasX, pieces[0].atlasX); // (the same picture, scaled)
  EXPECT_GT(bigger[0].width, pieces[0].width);
}

// Orbitron's small letters spaced apart (the user's: they crowded): a
// point between them at the 3DS's scales, less as they grow, none for
// titles; measured as drawn: each letter that much further along.
// Silkscreen keeps its own one-pixel gap
TEST(FontTest, SmallLettersAreSpacedApart) {
  EXPECT_FLOAT_EQ(kOrbitron.tracking(1), 1);
  EXPECT_FLOAT_EQ(kOrbitron.tracking(1.5625f), 1);
  EXPECT_GT(kOrbitron.tracking(2), 0);
  EXPECT_LT(kOrbitron.tracking(2), 1);
  EXPECT_FLOAT_EQ(kOrbitron.tracking(3.125f), 0);
  for (const float scale : {1.0f, 1.25f, 1.5625f, 2.0f}) {
    std::vector<TextPiece> one, two;
    kOrbitron.layOut("H", scale, one);
    kOrbitron.layOut("HH", scale, two);
    ASSERT_EQ(two.size(), 2u);
    EXPECT_FLOAT_EQ(two[1].x - two[0].x, kOrbitron.width("H", scale) + kOrbitron.tracking(scale))
        << scale;
    EXPECT_FLOAT_EQ(kOrbitron.width("HH", scale),
                    2 * kOrbitron.width("H", scale) + kOrbitron.tracking(scale))
        << scale;
  }
  for (const float scale : {1.0f, 2.0f})
    EXPECT_FLOAT_EQ(kSilkscreen.tracking(scale), 0);
}

// Words asked for at 1.5 (the splash's "Vibe Coding by James", the top
// screen's card names) drawn half again as large as at 1, as they were
// before Silkscreen: at whole sizes only it drew them at 1, much smaller
// (the user's). Each pixel one or two points, alternately, edge to edge,
// and measuring says what's drawn
TEST(FontTest, SilkscreenAtOneAndAHalfIsHalfAgainAsLarge) {
  const std::string_view title = "Vibe Coding by James";
  EXPECT_FLOAT_EQ(kSilkscreen.width(title, 1.5f), 1.5f * kSilkscreen.width(title));
  EXPECT_GE(kSilkscreen.ink(title, 1.5f).height, 1.4f * kSilkscreen.ink(title).height);
  EXPECT_LE(kSilkscreen.width(title, 1.5f), 256 - 16); // (it still fits the DS's screen)
  EXPECT_GE(kSilkscreen.ink("H", 1.5f).height, 7); // (5 rows: 7 or 8 points, by where they start)
  EXPECT_LE(kSilkscreen.ink("H", 1.5f).height, 8);
  EXPECT_FLOAT_EQ(kSilkscreen.lineHeight(1.5f), std::floor(1.5f * kSilkscreen.lineHeight()));
  std::vector<TextPiece> pieces;
  kSilkscreen.layOut("H", 1.5f, pieces);
  for (const TextPiece &piece : pieces) {
    EXPECT_FLOAT_EQ(piece.x, std::floor(piece.x)); // (on whole points)
    EXPECT_FLOAT_EQ(piece.y, std::floor(piece.y));
    EXPECT_GE(piece.height, 1);
    EXPECT_LE(piece.height, 2);
  }
  // (a run's edges where its pixels' edges fall: runs side by side meet)
  const FontRectangle a = Font::sized({0, 0, 1, 1}, 3), b = Font::sized({1, 0, 1, 1}, 3);
  EXPECT_EQ(a.x + a.width, b.x);
  EXPECT_EQ(a.width + b.width, 3);
}

// Both fonts: a text's ink inside its width and lines, a new line a line
// height lower, the widest line its width
TEST(FontTest, MeasuringFollowsTheLetters) {
  for (const Font *font : {&kSilkscreen, &kOrbitron}) {
    const std::string all = everyCharacter();
    const Overlay::Ink ink = font->ink(all);
    EXPECT_GE(ink.left, 0);
    EXPECT_GE(ink.top, 0);
    EXPECT_LE(ink.left + ink.width, font->width(all) + 1);
    EXPECT_LE(ink.top + ink.height, font->lineHeight());
    EXPECT_FLOAT_EQ(font->width("ab\nabcd"), font->width("abcd"));
    EXPECT_GE(font->ink("a\na").height, font->lineHeight());
    EXPECT_EQ(font->ink("").width, 0);
    EXPECT_GT(font->width("Hello"), font->width("Hi"));
  }
}

// The DS's whole-number runs are the pieces, before they're scaled
TEST(FontTest, PixelRectanglesAreThePiecesUnscaled) {
  std::vector<FontRectangle> runs;
  kSilkscreen.pixelRectangles("Rock 12\n+ 7", runs);
  std::vector<TextPiece> pieces;
  kSilkscreen.layOut("Rock 12\n+ 7", 3, pieces);
  ASSERT_EQ(runs.size(), pieces.size());
  for (std::size_t i = 0; i < runs.size(); ++i) {
    EXPECT_FLOAT_EQ(pieces[i].x, 3.0f * runs[i].x);
    EXPECT_FLOAT_EQ(pieces[i].y, 3.0f * runs[i].y);
    EXPECT_FLOAT_EQ(pieces[i].width, 3.0f * runs[i].width);
  }
  kOrbitron.pixelRectangles("Rock", runs);
  EXPECT_TRUE(runs.empty());
}

// A test can take the platform's font as another's while it draws a
// console's screen (a DS's, in Silkscreen, on a desktop): the overlay's
// measures follow, nested, and each puts back the one before
TEST(FontTest, ThePlatformsFontCanBeTakenAsAnother) {
  const Font &own = Font::platform();
  {
    const Font::PlatformAs asDs(kSilkscreen);
    EXPECT_EQ(&Font::platform(), &kSilkscreen);
    EXPECT_FLOAT_EQ(Overlay::textWidth("Build"), kSilkscreen.width("Build"));
    {
      const Font::PlatformAs as3ds(kOrbitron);
      EXPECT_EQ(&Font::platform(), &kOrbitron);
    }
    EXPECT_EQ(&Font::platform(), &kSilkscreen);
  }
  EXPECT_EQ(&Font::platform(), &own);
}

// A desktop's Orbitron is the consoles' at their sizes (the same advances,
// and each letter's picture the same, pixel for pixel), and bigger sizes
// past them up to 10, so its big words are drawn from letters baked near
// their size; its atlas 1 MiB, the consoles' 128 KiB as it was
TEST(FontTest, ADesktopsOrbitronIsTheConsolesWithBiggerSizes) {
  const SmoothFontData &console = *kOrbitron.smooth(), &desktop = *kOrbitronDesktop.smooth();
  ASSERT_EQ(desktop.advances.size(), console.advances.size());
  for (std::size_t i = 0; i < console.advances.size(); ++i)
    EXPECT_FLOAT_EQ(desktop.advances[i], console.advances[i]);
  EXPECT_FLOAT_EQ(desktop.lineHeight, console.lineHeight);
  ASSERT_GT(desktop.sizes.size(), console.sizes.size());
  for (std::size_t s = 0; s < console.sizes.size(); ++s) {
    ASSERT_FLOAT_EQ(desktop.sizes[s].scale, console.sizes[s].scale);
    for (std::size_t c = 0; c < kCharacterCount; ++c) {
      const AtlasGlyph &a = console.sizes[s].glyphs[c], &b = desktop.sizes[s].glyphs[c];
      ASSERT_EQ(a.width, b.width);
      ASSERT_EQ(a.height, b.height);
      EXPECT_EQ(a.left, b.left);
      EXPECT_EQ(a.top, b.top);
      for (int y = 0; y < a.height; ++y)
        for (int x = 0; x < a.width; ++x)
          ASSERT_EQ(
              console.atlas[static_cast<std::size_t>((a.y + y) * console.atlasWidth + a.x + x)],
              desktop.atlas[static_cast<std::size_t>((b.y + y) * desktop.atlasWidth + b.x + x)])
              << "size " << s << " character " << c;
    }
  }
  EXPECT_FLOAT_EQ(desktop.sizes.back().scale, 10);
  EXPECT_EQ(console.atlasWidth * console.atlasHeight, 128 * 1024);
  EXPECT_EQ(desktop.atlasWidth * desktop.atlasHeight, 1024 * 1024);
}

// Off the consoles the platform's font is a desktop's Orbitron
TEST(FontTest, ADesktopDrawsItsOwnOrbitron) { EXPECT_EQ(&Font::platform(), &kOrbitronDesktop); }

// Big words are drawn from a size baked near theirs: a heading at 3.9 on a
// 1440 x 900 board from the 4 (the consoles' largest, 3.125, was magnified
// 1.25 times), a title at 6.25 from its own
TEST(FontTest, ADesktopsBigWordsAreBakedNearTheirSize) {
  for (const auto &[scale, baked] :
       {std::pair{3.9f, 4.0f}, std::pair{6.25f, 6.25f}, std::pair{9.5f, 10.0f}}) {
    std::vector<TextPiece> pieces;
    kOrbitronDesktop.layOut("H", scale, pieces);
    ASSERT_EQ(pieces.size(), 1u);
    EXPECT_NEAR(pieces[0].width / pieces[0].atlasWidth, scale / baked, 1e-4f) << scale;
  }
  std::vector<TextPiece> console;
  kOrbitron.layOut("H", 6.25f, console);
  EXPECT_NEAR(console[0].width / console[0].atlasWidth, 2, 1e-4f); // (from 3.125)
}

// On a screen of two pixels a point (Retina) the letters come from the size
// baked for twice the scale, drawn in the same places at the same size:
// only their pictures are sharper; what's measured doesn't change
TEST(FontTest, ARetinaScreensLettersAreBakedForItsPixels) {
  for (const float scale : {1.0f, 1.5625f, 2.0f, 3.125f, 4.0f}) {
    std::vector<TextPiece> points, pixels;
    kOrbitronDesktop.layOut("Build", scale, points);
    kOrbitronDesktop.layOut("Build", scale, pixels, 2);
    ASSERT_EQ(points.size(), pixels.size());
    for (std::size_t i = 0; i < points.size(); ++i) {
      // (each letter's box within a point and a half of a point's: baked
      // apart, each size's smoothed edge is a whole pixel of its own)
      constexpr float kEdges = 1.5f;
      EXPECT_NEAR(pixels[i].x, points[i].x, kEdges) << scale;
      EXPECT_NEAR(pixels[i].width, points[i].width, kEdges) << scale;
      EXPECT_NEAR(pixels[i].height, points[i].height, kEdges) << scale;
      EXPECT_NEAR(pixels[i].atlasHeight / pixels[i].height, 2, 0.25f) << scale;
    }
  }
}
