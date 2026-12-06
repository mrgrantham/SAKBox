// The choosing screens drawn (ChoiceScreens): a touch on each part finds
// it, on a DS's screen and a 3DS's; the build screen offers Build only for
// a row that can be built; the pickers' cards draw, with their titles; and
// each screen is written out as a picture to look at
#include <CosmicHex/Handheld/CardFace.hpp>
#include <CosmicHex/Handheld/ChoiceScreens.hpp>
#include <CosmicHex/Handheld/FootButtons.hpp>
#include <CosmicHex/Handheld/Palette.hpp>

#include "TestPictures.hpp"
#include "TestTables.hpp"

#include <gtest/gtest.h>

#include <ScratchPadd/Scene/Font.hpp>

#include <array>
#include <cstdio>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace CosmicHex;
using namespace CosmicHex::Handheld;
using TestPictures::writeOut;
using What = ChoiceScreens::Touch::What;
namespace Scene = ScratchPadd::Scene;

// A picture of a DS's screen is drawn in the DS's own font, as the DS
// draws it (the second polish review: drawn in a desktop's, the pictures
// looked roomier than a DS's screen), and a 3DS's in the 3DS's
TEST(ChoiceScreensTest, EachConsolesPicturesAreInItsFont) {
  for (const int w : {256, 320}) {
    const auto wordsIn = [w](const Scene::Font *font) {
      Canvas canvas(w, w * 3 / 4);
      if (font)
        canvas.useFont(*font);
      canvas.text(4, 4, "Water, Crystals", Palette::kWords);
      return std::vector<Canvas::Colour>(canvas.pixels().begin(), canvas.pixels().end());
    };
    const TestPictures::AsConsole asConsole(w);
    EXPECT_EQ(&Scene::Font::platform(), &TestPictures::consoleFont(w)) << w;
    EXPECT_EQ(wordsIn(nullptr), wordsIn(&TestPictures::consoleFont(w))) << w;
  }
  EXPECT_EQ(&TestPictures::consoleFont(256), &Scene::Font::silkscreen());
  EXPECT_EQ(&TestPictures::consoleFont(320), &Scene::Font::orbitron());
}

TEST(ChoiceScreensTest, TheBuildScreen) {
  for (const auto &[w, h] : {std::pair{256, 192}, std::pair{320, 240}}) {
    const TestPictures::AsConsole asConsole(w);
    State state = TestTables::atFirstMain();
    state.player[static_cast<std::size_t>(state.turn)].resources = {2, 2, 1, 1, 1};
    const auto rows = buildRows(state);
    Canvas canvas(w, h);
    // A row that can be built, chosen: Build shows; touches find each part
    int canBuild = -1;
    for (std::size_t i = 0; i < rows.size(); ++i)
      if (rows[i].canBuild && canBuild < 0)
        canBuild = static_cast<int>(i);
    ASSERT_GE(canBuild, 0);
    ResourceIcons icons(costIconSize(w));
    ChoiceScreens::drawBuild(canvas, rows, canBuild, icons);
    writeOut(canvas, "build_" + std::to_string(w) + ".ppm");
    const float k = static_cast<float>(w) / 256;
    const auto row1 =
        ChoiceScreens::buildTouch(canvas.width(), rows.size(), w / 2, static_cast<int>(50 * k));
    ASSERT_TRUE(row1.has_value());
    if (row1) {
      EXPECT_EQ(row1->what, What::Item);
      EXPECT_EQ(row1->item, 1);
    }
    const auto back = ChoiceScreens::buildTouch(
        canvas.width(), rows.size(), static_cast<int>(10 * k), static_cast<int>(178 * k));
    ASSERT_TRUE(back.has_value());
    if (back) {
      EXPECT_EQ(back->what, What::Back);
    }
    // Build's button green where it is; with nothing buildable chosen, not
    const auto green = canvas.at(static_cast<int>(200 * k), static_cast<int>(171 * k));
    EXPECT_GT(green.g, green.r);
    Canvas none(w, h);
    ChoiceScreens::drawBuild(none, rows, -1, icons);
    EXPECT_EQ(none.at(static_cast<int>(200 * k), static_cast<int>(171 * k)).g, 24);
  }
}

// The log of turns: the latest first, each wrapped to the screen, its
// first line starting with the player's name; as many whole turns as fit
// above Back, the rest a scroll away; Back touched
TEST(ChoiceScreensTest, TheLogOfTurns) {
  std::vector<TurnLog::Turn> turns;
  turns.reserve(TurnLog::kKept);
  for (int t = 0; t < static_cast<int>(TurnLog::kKept); ++t)
    turns.push_back({.player = t % 4,
                     .round = t / 4 + 1,
                     .who = std::array{"You", "Vega", "Lyra", "Orion"}[t % 4],
                     .what = t % 3 == 0 ? "passed"
                                        : "built a ship, moved a ship x2, traded 4 fuel for 1 "
                                          "water, bought a card, revealed Occupier"});
  for (const auto &[w, h] : {std::pair{256, 192}, std::pair{320, 240}}) {
    const TestPictures::AsConsole asConsole(w);
    const ChoiceScreens::LogLayout l = ChoiceScreens::logLayout(w, h, turns, 0);
    ASSERT_FALSE(l.lines.empty());
    EXPECT_TRUE(l.lines.front().startsTurn);
    EXPECT_EQ(l.lines.front().who, turns.back().who + ":"); // (the latest first)
    EXPECT_EQ(l.lines.front().player, turns.back().player);
    EXPECT_GT(l.lines.front().top, l.heading.bottom);
    EXPECT_TRUE(l.earlier); // (not all of them fit)
    EXPECT_FALSE(l.later);
    const float k = static_cast<float>(w) / 256;
    for (const ChoiceScreens::LogLine &line : l.lines) {
      EXPECT_LE(line.top + ScratchPadd::Scene::Overlay::lineHeight(), FootButtons::backArea(w).y);
      EXPECT_LE(ScratchPadd::Scene::Overlay::textWidth(line.who + (line.who.empty() ? "" : " ") +
                                                       line.words),
                static_cast<float>(w) - 16 * k + 0.5f);
    }
    // (scrolled: the next latest first, the latest above)
    const ChoiceScreens::LogLayout down = ChoiceScreens::logLayout(w, h, turns, 1);
    EXPECT_TRUE(down.later);
    EXPECT_EQ(down.lines.front().who, turns[turns.size() - 2].who + ":");
    Canvas canvas(w, h);
    ChoiceScreens::drawLog(canvas, turns, 0);
    writeOut(canvas, "log_" + std::to_string(w) + ".ppm");
    const FootButtons::Area back = FootButtons::backArea(w);
    const auto touched = ChoiceScreens::logTouch(w, static_cast<int>(back.x + back.width / 2),
                                                 static_cast<int>(back.y + back.height / 2));
    ASSERT_TRUE(touched.has_value());
    if (touched) {
      EXPECT_EQ(touched->what, What::Back);
    }
    EXPECT_FALSE(ChoiceScreens::logTouch(w, w / 2, h / 2).has_value());
  }
}

TEST(ChoiceScreensTest, TheResourcePicker) {
  std::vector<Action> legal;
  legal.reserve(kResources);
  for (int r = 0; r < kResources; ++r)
    legal.push_back({Action::Kind::ChooseHome, r});
  const Pickers::ResourceChoice choice{"Your home pays 1", "Choose which resource", 1, legal};
  for (const int w : {256, 320}) {
    const TestPictures::AsConsole asConsole(w);
    Canvas canvas(w, w * 3 / 4);
    CardSprites cards(pickerCardWidth(w));
    while (!cards.prepare()) {
    }
    ChoiceScreens::drawResources(canvas, choice, {Resource::Fuel}, {4, 0, 1, 1, 1}, false, cards);
    writeOut(canvas, "resources_" + std::to_string(w) + ".ppm");
    const float k = static_cast<float>(w) / 256;
    for (int r = 0; r < kResources; ++r) {
      const auto touched = ChoiceScreens::resourcesTouch(
          canvas.width(), static_cast<int>((6 + 49 * r + 24) * k), static_cast<int>(60 * k));
      ASSERT_TRUE(touched.has_value());
      if (touched) {
        EXPECT_EQ(touched->item, r);
      }
    }
    // Each card drawn: its band's colour where its title goes, not the ground
    const auto band = canvas.at(static_cast<int>((6 + 49 * 2 + 4) * k), static_cast<int>(45 * k));
    EXPECT_NE(band.b, 42);
  }
}

TEST(ChoiceScreensTest, ThePlayerPicker) {
  State state = newGame(4);
  Pickers::PlayerChoice choice{
      3, {{1, 5, {Action::Kind::MoveBlockade, 3, 1}}, {3, 9, {Action::Kind::MoveBlockade, 3, 3}}}};
  const TestPictures::AsConsole asDs(256);
  Canvas canvas(256, 192);
  CardSprites cards(pickerCardWidth(256));
  const PlayerNames names = PlayerNames::forGame(4, 0, "James", 7);
  ChoiceScreens::drawPlayers(canvas, choice, names, 0, 2, Art::CardBack::Rings, cards);
  writeOut(canvas, "players_256.ppm");
  const auto first = ChoiceScreens::playersTouch(canvas.width(), 2, 128, 60);
  const auto second = ChoiceScreens::playersTouch(canvas.width(), 2, 128, 120);
  ASSERT_TRUE(first.has_value() && second.has_value());
  if (first && second) {
    EXPECT_EQ(first->item, 0);
    EXPECT_EQ(second->item, 1);
  }
  // Which card: each 9 pixels on from the last, from 80 across
  const auto third = ChoiceScreens::playersTouch(canvas.width(), 2, 80 + 2 * 9 + 3, 60);
  ASSERT_TRUE(third.has_value());
  if (third) {
    EXPECT_EQ(third->card, 2);
  }
}

// The steal screen names each player as every screen does (the polish
// review's: it said "P2" and "P4"): their name drawn, so other names draw
// otherwise, where it is, and in their colour
TEST(ChoiceScreensTest, TheStealScreenNamesThePlayers) {
  const Pickers::PlayerChoice choice{
      3, {{1, 5, {Action::Kind::MoveBlockade, 3, 1}}, {3, 9, {Action::Kind::MoveBlockade, 3, 3}}}};
  CardSprites cards(pickerCardWidth(256));
  const PlayerNames names = PlayerNames::forGame(4, 0, "James", 7);
  PlayerNames others = names;
  for (std::uint64_t seed = 8; others[1] == names[1]; ++seed)
    others = PlayerNames::forGame(4, 0, "James", seed);
  const TestPictures::AsConsole asDs(256);
  Canvas one(256, 192), other(256, 192);
  ChoiceScreens::drawPlayers(one, choice, names, 0, 0, Art::CardBack::Rings, cards);
  ChoiceScreens::drawPlayers(other, choice, others, 0, 0, Art::CardBack::Rings, cards);
  // (the first row's name: from its left, 8 in, to where its cards start)
  int differ = 0, inColour = 0;
  const Canvas::Colour colour = Palette::player(1);
  for (int y = 40; y < 60; ++y)
    for (int x = 12; x < 78; ++x) {
      const auto a = one.at(x, y), b = other.at(x, y);
      differ += a.r != b.r || a.g != b.g || a.b != b.b ? 1 : 0;
      inColour += a.r == colour.r && a.g == colour.g && a.b == colour.b ? 1 : 0;
    }
  EXPECT_GT(differ, 0);
  EXPECT_GT(inColour, 0);
}

// The cards screen: four cards, the chosen one's words under them and Play
// (a touch on each card finds it; Back and Play at the foot); a Charter not
// met yet says so; and the keep screen's two cards
TEST(ChoiceScreensTest, TheCardsScreens) {
  const std::vector<HeldCard> held{{.contract = 99,
                                    .card = Art::Card::Enforcer,
                                    .kind = Action::Kind::PlayEnforcer,
                                    .playable = true},
                                   {.contract = 1,
                                    .card = Art::Card::SupplyDrop,
                                    .kind = Action::Kind::PlaySupplyDrop,
                                    .playable = true},
                                   {.contract = 2,
                                    .card = Art::Card::CharterOccupier,
                                    .charter = true,
                                    .kind = Action::Kind::RevealContract,
                                    .playable = false,
                                    .why = "Not met yet"},
                                   {.contract = 3,
                                    .card = Art::Card::ShipyardSurplus,
                                    .kind = Action::Kind::PlayShipyard,
                                    .playable = true}};
  for (const int w : {256, 320}) {
    const TestPictures::AsConsole asConsole(w);
    Canvas canvas(w, w * 3 / 4);
    CardSprites sprites(1); // (resized to the screen's cards as it's drawn)
    ChoiceScreens::drawCards(canvas, held, 0, sprites);
    writeOut(canvas, "cards_" + std::to_string(w) + ".ppm");
    ChoiceScreens::drawCards(canvas, held, 2, sprites);
    writeOut(canvas, "cards_charter_" + std::to_string(w) + ".ppm");
    // Each card is found where it's drawn, in turn
    int found = 0;
    for (int y = 0; y < w * 3 / 4; y += 2)
      for (int x = 0; x < w; x += 2)
        if (const auto t = ChoiceScreens::cardsTouch(w, w * 3 / 4, held.size(), x, y);
            t && t->what == What::Item && t->item == found)
          ++found;
    EXPECT_EQ(found, 4);
    const KeepChoice keep{
        .cards = {Art::Card::InterstellarCartel, Art::Card::CharterDeepSpaceRelay},
        .actions = {Action{Action::Kind::KeepContract, 5}, Action{Action::Kind::KeepContract, 6}}};
    ChoiceScreens::drawKeep(canvas, keep, 1, sprites);
    writeOut(canvas, "keep_" + std::to_string(w) + ".ppm");
  }
}

// The trade room drawn: the bank's tab with a trade picked, and answering
// an offer (pictures in the test's outputs)
TEST(ChoiceScreensTest, TheTradeRoom) {
  State state = newGame(4, agreedRules(boardR3(), 4), 0);
  state.player[0].resources = {5, 1, 2, 0, 1};
  state.phase = Phase::Trading;
  TradeRoom room;
  room.setNames(PlayerNames::forGame(4, 0, "James", 7));
  room.update(state, Game::legalActions(state), true);
  room.add(TradeRoom::Side::Give, Resource::Minerals);
  room.add(TradeRoom::Side::Get, Resource::Food);
  for (const int w : {256, 320}) {
    const TestPictures::AsConsole asConsole(w);
    const int h = w * 3 / 4;
    Canvas canvas(w, h);
    CardSprites cards(1); // (resized to the trade room's cards as it's drawn)
    TradeRoom shown = room;
    ChoiceScreens::drawTrade(canvas, shown, cards);
    writeOut(canvas, "trade_bank_" + std::to_string(w) + ".ppm");
    EXPECT_TRUE(ChoiceScreens::tradeTouch(w, h, shown, w / 12, h / 20).has_value()); // (a tab)
    shown.choosePartner(2);
    shown.add(TradeRoom::Side::Give, Resource::Fuel);
    shown.add(TradeRoom::Side::Give, Resource::Fuel);
    shown.add(TradeRoom::Side::Get, Resource::Water);
    ChoiceScreens::drawTrade(canvas, shown, cards);
    writeOut(canvas, "trade_player_" + std::to_string(w) + ".ppm");
    // Each card and its minus found where they're drawn, in both rows
    const ChoiceScreens::TradeLayout l = ChoiceScreens::tradeLayout(w, h);
    using TradeWhat = ChoiceScreens::TradeTouch::What;
    const auto middle = [](const ChoiceScreens::Box &b) {
      return std::pair{static_cast<int>(b.x + b.w / 2), static_cast<int>(b.y + b.h / 2)};
    };
    for (const auto &[side, top] :
         {std::pair{TradeRoom::Side::Give, l.giveTop}, std::pair{TradeRoom::Side::Get, l.getTop}})
      for (int r = 0; r < kResources; ++r) {
        const auto [cx, cy] = middle(l.card(top, r));
        const auto [mx, my] = middle(l.minus(top, r));
        const auto card = ChoiceScreens::tradeTouch(w, h, shown, cx, cy);
        const auto minus = ChoiceScreens::tradeTouch(w, h, shown, mx, my);
        ASSERT_TRUE(card.has_value() && minus.has_value());
        if (card && minus) {
          EXPECT_EQ(card->what, TradeWhat::Add);
          EXPECT_EQ(card->side, side);
          EXPECT_EQ(card->resource, static_cast<Resource>(r));
          EXPECT_EQ(minus->what, TradeWhat::Remove);
          EXPECT_EQ(minus->side, side);
          EXPECT_EQ(minus->resource, static_cast<Resource>(r));
        }
      }
  }
}

namespace {
float silkscreenLine(float scale) { return Scene::Font::silkscreen().lineHeight(scale); }
float silkscreenWidth(std::string_view text, float scale) {
  return Scene::Font::silkscreen().width(text, scale);
}
float orbitronLine(float scale) { return Scene::Font::orbitron().lineHeight(scale); }
float orbitronWidth(std::string_view text, float scale) {
  return Scene::Font::orbitron().width(text, scale);
}
// Each console's bottom screen in its own font: the DS's in Silkscreen,
// the 3DS's in Orbitron
struct Screen {
  int width, height;
  TextMeasure measure;
};
const std::array<Screen, 2> kScreens{Screen{256, 192, {silkscreenLine, silkscreenWidth}},
                                     Screen{320, 240, {orbitronLine, orbitronWidth}}};
bool inside(const ChoiceScreens::Box &inner, const ChoiceScreens::Box &outer) {
  return inner.x >= outer.x && inner.y >= outer.y && inner.x + inner.w <= outer.x + outer.w &&
         inner.y + inner.h <= outer.y + outer.h;
}
bool apart(const ChoiceScreens::Box &a, const ChoiceScreens::Box &b) {
  return a.x + a.w <= b.x || b.x + b.w <= a.x || a.y + a.h <= b.y || b.y + b.h <= a.y;
}
// The buttons' row's top (the screens' Back, a DS's 168 scaled)
float buttonsTop(int width) { return 168.0f * static_cast<float>(width) / 256; }
} // namespace

// The trade room shows whole cards, 2:3 (CardFace's one shape), on both
// consoles' screens in their fonts: each row of five inside the screen,
// under its label, the two rows apart, the deal under them and over the
// buttons; on each card its count under its title band, and its minus and
// how many you hold ("of 9" fitting) in its foot, clear of its icon
TEST(ChoiceScreensTest, TheTradeRoomShowsWholeCards) {
  for (const Screen &s : kScreens) {
    const ChoiceScreens::TradeLayout l = ChoiceScreens::tradeLayout(s.width, s.height, s.measure);
    SCOPED_TRACE(s.width);
    std::printf("trade room on %d x %d: cards %d x %d\n", s.width, s.height, l.cardWidth,
                l.cardHeight);
    EXPECT_EQ(l.cardHeight, CardFace::heightOf(l.cardWidth));
    EXPECT_GE(l.cardWidth, 32 * s.width / 256); // (as big as they were)
    const ChoiceScreens::Box screen{0, 0, static_cast<float>(s.width), buttonsTop(s.width)};
    EXPECT_GE(l.getLabel.top, 20.0f * static_cast<float>(s.width) / 256); // (under the tabs)
    EXPECT_LE(l.getLabel.bottom, l.getTop);
    EXPECT_LE(l.getTop + static_cast<float>(l.cardHeight), l.giveLabel.top);
    EXPECT_LE(l.giveLabel.bottom, l.giveTop);
    EXPECT_LE(l.giveTop + static_cast<float>(l.cardHeight), l.deal.top);
    EXPECT_LE(l.deal.bottom, buttonsTop(s.width));
    for (const float top : {l.getTop, l.giveTop})
      for (int r = 0; r < kResources; ++r) {
        const ChoiceScreens::Box card = l.card(top, r);
        EXPECT_TRUE(inside(card, screen)) << r;
        if (r > 0) {
          EXPECT_TRUE(apart(card, l.card(top, r - 1))) << r;
        }
        EXPECT_TRUE(inside(l.count(top, r), card)) << r;
        EXPECT_TRUE(inside(l.minus(top, r), card)) << r;
        EXPECT_TRUE(apart(l.minus(top, r), l.held(top, r))) << r;
        EXPECT_LE(s.measure.width("of 9", 1), l.held(top, r).w) << r;
        // (the foot under the icon)
        const Art::CardArea icon = CardFace::iconOf(static_cast<Art::Card>(r));
        const float u = card.w / Art::kCardWidth;
        EXPECT_GE(l.minus(top, r).y, card.y + (icon.y + icon.height) * u) << r;
        // (the count under the title band, never over the resource's name:
        // the polish review's "Foo|1"; in the art band's corner)
        const Art::CardArea art = CardFace::artOf(static_cast<Art::Card>(r));
        const ChoiceScreens::Box artBand{card.x + art.x * u, card.y + art.y * u, art.width * u,
                                         art.height * u};
        EXPECT_GE(l.count(top, r).y, card.y + (Art::kCardTitle.y + Art::kCardTitle.height) * u)
            << r;
        EXPECT_TRUE(inside(l.count(top, r), artBand)) << r;
        EXPECT_TRUE(apart(l.count(top, r), l.minus(top, r))) << r;
      }
  }
}

// The cards screen shows whole cards, 2:3, for one card to the most it
// shows, on both consoles' screens in their fonts: inside the screen,
// under its heading and over the chosen card's words, no two touching,
// as big as they were for four (a DS's 56, four across) and never less
// than half that; the words over the buttons
TEST(ChoiceScreensTest, TheCardsScreenShowsWholeCards) {
  for (const Screen &s : kScreens)
    for (std::size_t n = 1; n <= ChoiceScreens::CardsLayout::kMostCards; ++n) {
      SCOPED_TRACE(std::to_string(s.width) + " " + std::to_string(n));
      const ChoiceScreens::CardsLayout l =
          ChoiceScreens::cardsLayout(s.width, s.height, n, s.measure);
      ASSERT_EQ(l.cards.size(), n);
      std::printf("cards screen on %d x %d, %zu cards: %d x %d\n", s.width, s.height, n,
                  l.cardWidth, l.cardHeight);
      EXPECT_EQ(l.cardHeight, CardFace::heightOf(l.cardWidth));
      EXPECT_GE(l.cardWidth, 26 * s.width / 256); // (eight: two rows of four, near half of four's)
      if (n <= 4) {
        EXPECT_GE(l.cardWidth, 48 * s.width / 256); // (in one row, as big as before or near it)
        EXPECT_LE(l.cardWidth, 56 * s.width / 256);
      }
      const ChoiceScreens::Box room{0, l.heading.bottom, static_cast<float>(s.width),
                                    l.wordsTop - l.heading.bottom};
      for (std::size_t i = 0; i < n; ++i) {
        EXPECT_TRUE(inside(l.cards[i], room)) << i;
        EXPECT_EQ(static_cast<int>(l.cards[i].h),
                  CardFace::heightOf(static_cast<int>(l.cards[i].w)))
            << i;
        for (std::size_t j = 0; j < i; ++j)
          EXPECT_TRUE(apart(l.cards[i], l.cards[j])) << i << " " << j;
      }
      EXPECT_LE(l.wordsTop + Scene::stackHeight(
                                 std::array{1.0f, s.width >= 307 ? 1.5f : 1.0f, 1.0f, 1.0f, 1.0f},
                                 2.0f * static_cast<float>(s.width) / 256, s.measure.lineHeight),
                buttonsTop(s.width) + 0.01f);
    }
}

// The build screen's costs as the resources' icons, those you lack marked
// (the user's: which you have and which you lack, at a glance), and what
// each row gives; its parts apart, inside their row, on a DS (Silkscreen)
// and a 3DS (the platform's font)
TEST(ChoiceScreensTest, TheBuildScreenShowsWhatYouLackAndWhatEachGives) {
  State state = TestTables::atFirstMain();
  state.player[static_cast<std::size_t>(state.turn)].resources = {1, 0, 0, 0, 0};
  const auto rows = buildRows(state);
  const BuildRow &ship = rows[0];
  ASSERT_EQ(ship.what, Buildable::Ship);
  for (std::size_t r = 0; r < ship.cost.size(); ++r)
    EXPECT_EQ(ship.lacking[r], std::max(0, ship.cost[r] - (r == 0 ? 1 : 0))) << r;
  for (const BuildRow &row : rows)
    EXPECT_STREQ(row.gives, givesOf(row.what));
  EXPECT_STREQ(givesOf(Buildable::Station), "+1 point");
  for (const auto &[w, measure] : {std::pair{256, TextMeasure{silkscreenLine, silkscreenWidth}},
                                   std::pair{320, TextMeasure{}}}) {
    const TestPictures::AsConsole asConsole(w);
    for (std::size_t i = 0; i < rows.size(); ++i) {
      const auto l = ChoiceScreens::buildRowLayout(w, i, rows[i], measure);
      const float right = l.cost.empty() ? l.name.x + l.name.w : l.cost.back().x + l.cost.back().w;
      EXPECT_LT(right, l.gives.x) << w << " " << nameOf(rows[i].what);
      EXPECT_LE(l.gives.x + l.gives.w, l.row.x + l.row.w) << w;
      for (const auto &box : l.cost)
        EXPECT_LE(box.y + box.h + 2, l.note.y) << w; // (its mark under it, clear of the note)
    }
    // Drawn: a red mark under each icon you lack, none under one you hold
    Canvas canvas(w, w * 3 / 4);
    ResourceIcons icons(costIconSize(w));
    ChoiceScreens::drawBuild(canvas, rows, 0, icons);
    writeOut(canvas, "build_lacking_" + std::to_string(w) + ".ppm");
    const auto l = ChoiceScreens::buildRowLayout(w, 0, ship);
    // (a pixel or two under it: its foot isn't a whole pixel on a 3DS)
    const auto markUnder = [&](const ChoiceScreens::Box &box) {
      bool red = false;
      for (int dy = 1; dy <= 3; ++dy) {
        const auto c =
            canvas.at(static_cast<int>(box.x + box.w / 2), static_cast<int>(box.y + box.h) + dy);
        red = red || (c.r > 200 && c.g < 160);
      }
      return red;
    };
    ASSERT_EQ(l.cost.size(), 3u); // (minerals, fuel, water)
    EXPECT_FALSE(markUnder(l.cost[0]));
    EXPECT_TRUE(markUnder(l.cost[1]));
    EXPECT_TRUE(markUnder(l.cost[2]));
  }
}

// One look for what's chosen on the steal screen, as on every list (the
// user's: a white outline on one row and a yellow player's on the other
// left it unclear): the chosen row outlined in amber, the other in the
// rows' plain edge, whatever its player's colour
TEST(ChoiceScreensTest, TheStealScreenHasOneChosenLook) {
  const Pickers::PlayerChoice choice{
      3, {{1, 5, {Action::Kind::MoveBlockade, 3, 1}}, {3, 9, {Action::Kind::MoveBlockade, 3, 3}}}};
  CardSprites cards(pickerCardWidth(256));
  for (const int chosen : {0, 1}) {
    Canvas canvas(256, 192);
    ChoiceScreens::drawPlayers(canvas, choice, PlayerNames::forGame(4, 0, "James", 7), chosen, 0,
                               Art::CardBack::Rings, cards);
    // (each row's left edge, part way down: rows at 36 and 98, 54 tall)
    for (const int row : {0, 1}) {
      const auto edge = canvas.at(8, 36 + 62 * row + 20);
      const bool amber = edge.r == 255 && edge.g == 214 && edge.b == 90;
      EXPECT_EQ(amber, row == chosen) << chosen << " " << row;
    }
  }
}
