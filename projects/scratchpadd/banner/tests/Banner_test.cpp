// A banner: the band fading in and out, the words in
// from the right to the middle, held, then off to the left; over after its
// time, and not before it starts
#include <ScratchPadd/Banner/Banner.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <optional>
#include <string>
#include <utility>

using ScratchPadd::Banner;

TEST(BannerTest, InHoldOut) {
  Banner banner(256);
  EXPECT_FALSE(banner.at(0).has_value()); // (not started)
  banner.start(10, "YOUR TURN", "roll the dice", {235, 70, 70});
  const auto first = banner.at(10);
  ASSERT_TRUE(first.has_value());
  EXPECT_FLOAT_EQ(first->bandAlpha, 0);
  EXPECT_GT(first->wordsX, 256); // (off to the right)
  // Held in the middle, the band full
  const auto held = banner.at(10 + 1.0);
  ASSERT_TRUE(held.has_value());
  EXPECT_FLOAT_EQ(held->wordsX, 128);
  EXPECT_FLOAT_EQ(held->bandAlpha, 1);
  EXPECT_EQ(held->title, "YOUR TURN");
  // Going: left of the middle, the band fading
  const auto going = banner.at(10 + banner.seconds() - 0.1);
  ASSERT_TRUE(going.has_value());
  EXPECT_LT(going->wordsX, 0);
  EXPECT_LT(going->bandAlpha, 1);
  EXPECT_FALSE(banner.at(10 + banner.seconds() + 0.01).has_value());
  EXPECT_GT(banner.seconds(), 3.0f);
  // (on a wider screen since: held in its middle)
  banner.setScreenWidth(1000);
  banner.start(20, "YOUR TURN", "roll the dice", {235, 70, 70});
  EXPECT_FLOAT_EQ(banner.at(20 + 1.0)->wordsX, 500);
  EXPECT_LT(banner.seconds(), 4.0f);
}

// The words held still in the middle about two and a half seconds once
// they're in (the user's: at 1.3 s they went before they were read); the
// sweeps in and out as quick as they were
TEST(BannerTest, TheWordsHoldLongEnoughToRead) {
  Banner banner(256);
  banner.start(0, "YOUR TURN", "", {235, 70, 70});
  const double settled = Banner::kWordsInAfter + Banner::kWordsIn;
  EXPECT_FLOAT_EQ(banner.at(settled)->wordsX, 128);
  EXPECT_FLOAT_EQ(banner.at(settled + 2.5)->wordsX, 128);           // (still held)
  EXPECT_LT(banner.at(settled + Banner::kHold + 0.1)->wordsX, 128); // (going)
  EXPECT_GE(Banner::kHold, 2.5);
  EXPECT_DOUBLE_EQ(Banner::kWordsIn, 0.45);
  EXPECT_DOUBLE_EQ(Banner::kWordsOut, 0.35);
}

// Slides on one band: the first's words go off as the second's come in; a
// waiting slide holds (the band up, the words in the middle) until it's
// released, and only then does the band go
TEST(BannerTest, SlidesAndOneThatWaits) {
  Banner banner(256);
  banner.start(0, {{"YOUR TURN", ""}, {"ROLL THE DICE", "touch Roll", true}}, {235, 70, 70});
  EXPECT_EQ(banner.at(1.0)->title, "YOUR TURN");
  EXPECT_TRUE(banner.moving(1.0));
  const auto held = banner.at(10);
  ASSERT_TRUE(held.has_value());
  EXPECT_EQ(held->title, "ROLL THE DICE");
  EXPECT_FLOAT_EQ(held->wordsX, 128);
  EXPECT_FLOAT_EQ(held->bandAlpha, 1);
  EXPECT_TRUE(banner.waiting(10));
  EXPECT_FALSE(banner.moving(10));
  EXPECT_TRUE(banner.at(1000).has_value()); // (still there)
  banner.release(1000);
  EXPECT_TRUE(banner.moving(1000.1));
  EXPECT_LT(banner.at(1000.3)->wordsX, 128); // (going)
  EXPECT_FALSE(banner.at(1001).has_value()); // (gone, the band faded)
}

// A prompt added while the turn's banner shows comes on the same band;
// after it's gone, a new banner. B (hurry) goes straight to the prompt
TEST(BannerTest, ThenOnTheSameBandAndHurry) {
  Banner banner(256);
  banner.start(0, "YOUR TURN", "", {235, 70, 70});
  banner.then(0.5, {"ROLL THE DICE", "", true}, {235, 70, 70});
  EXPECT_EQ(banner.at(1.0)->title, "YOUR TURN");
  EXPECT_EQ(banner.at(5)->title, "ROLL THE DICE");
  banner.hurry(0.5);
  EXPECT_EQ(banner.at(0.5)->title, "ROLL THE DICE");
  EXPECT_TRUE(banner.waiting(0.5));
  EXPECT_FLOAT_EQ(banner.at(0.5)->bandAlpha, 1);
  Banner plain(256);
  plain.start(0, "YOUR TURN", "", {235, 70, 70});
  plain.hurry(0.2); // (nothing waits: gone)
  EXPECT_FALSE(plain.showing(0.2));
  plain.then(5, {"ROLL THE DICE", "", true}, {235, 70, 70}); // (after: a banner of its own)
  EXPECT_TRUE(plain.showing(5));
  EXPECT_FALSE(plain.waiting(5)); // (its words still coming in)
  EXPECT_TRUE(plain.waiting(6));
  EXPECT_NEAR(plain.remaining(5), Banner::kWordsInAfter + Banner::kWordsIn, 1e-9);
}

// The band just above the screen's middle, or from where its style says
// (a desktop's, clear of what's laid out in the middle), as tall either way
TEST(BannerTest, TheBandGoesWhereItsStyleSays) {
  Banner banner(400);
  banner.start(0, "PAUSED", "", {140, 146, 158});
  const auto look = banner.at(1);
  ASSERT_TRUE(look.has_value());
  const auto bandOf = [&](std::optional<float> top) {
    ScratchPadd::Scene::Overlay overlay;
    Banner::draw(overlay, *look, {.screenWidth = 400, .screenHeight = 240, .scale = 2, .top = top});
    const auto [low, high] =
        std::ranges::minmax(overlay.triangles(), {}, [](const auto &v) { return v.y; });
    return std::pair{low.y, high.y};
  };
  EXPECT_FLOAT_EQ(bandOf(std::nullopt).first, 240 * 0.42f);
  EXPECT_FLOAT_EQ(bandOf(30.0f).first, 30);
  EXPECT_FLOAT_EQ(bandOf(30.0f).second, 30 + Banner::heightAt(2));
}

// The words sweeping in from past the right edge are cut at the screen's
// sides, as the band is: on a desktop the screen is the board, and a turn's
// name crossed the panel docked beside it
TEST(BannerTest, TheWordsStayOnTheScreen) {
  Banner banner(400);
  banner.start(0, "ATLAS'S TURN", "thinking...", {200, 80, 80});
  // (part way in: the words' middle still near the right edge)
  const auto look = banner.at(Banner::kWordsInAfter + Banner::kWordsIn * 0.1);
  ASSERT_TRUE(look.has_value());
  ASSERT_GT(look->wordsX, 400 * 0.75f);
  ScratchPadd::Scene::Overlay overlay;
  Banner::draw(overlay, *look, {.screenWidth = 400, .screenHeight = 240, .scale = 2});
  ASSERT_EQ(overlay.texts().size(), 2U);
  for (const auto &text : overlay.texts()) {
    EXPECT_GE(text.clip.left, 0) << text.text;
    EXPECT_LE(text.clip.right, 400) << text.text;
  }
  // (and what's drawn after the band is not cut)
  overlay.text(500, 0, "after", {});
  EXPECT_EQ(overlay.texts().back().clip, ScratchPadd::Scene::Overlay::Clip{});
}

// Its note's words at the style's noteScale: 1 unless it says (a console's
// and every other app's, as they were); bigger with a bigger band (a
// desktop's board, its words grown with the board), still inside the band
TEST(BannerTest, TheNoteIsAsBigAsItsStyleSays) {
  Banner banner(400);
  banner.start(0, "VEGA'S TURN", "thinking...", {200, 80, 80});
  const auto look = banner.at(Banner::kWordsInAfter + Banner::kWordsIn + 0.1);
  ASSERT_TRUE(look.has_value());
  const auto noteOf = [&](Banner::Style style) {
    ScratchPadd::Scene::Overlay overlay;
    Banner::draw(overlay, *look, style);
    const auto note = std::ranges::find(overlay.texts(), std::string("thinking..."),
                                        &ScratchPadd::Scene::Overlay::Text::text);
    EXPECT_NE(note, overlay.texts().end());
    return *note;
  };
  EXPECT_FLOAT_EQ(noteOf({.screenWidth = 400, .screenHeight = 240, .scale = 1.5625f}).scale, 1);
  constexpr float kGrowth = 2;
  const Banner::Style grown{.screenWidth = 1104,
                            .screenHeight = 900,
                            .scale = 1.5625f * kGrowth,
                            .titleScale = 2 * kGrowth,
                            .noteScale = kGrowth,
                            .top = 100.0f};
  const auto note = noteOf(grown);
  EXPECT_FLOAT_EQ(note.scale, kGrowth);
  EXPECT_GT(note.y, 100); // (its top-left)
  EXPECT_LT(note.y + ScratchPadd::Scene::Overlay::lineHeight(kGrowth),
            100 + Banner::heightAt(grown.scale));
}
