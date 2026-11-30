#include <CosmicHex/Art.hpp>
#include <CosmicHex/Handheld/BoardPicture.hpp>
#include <CosmicHex/Handheld/BoardPieces.hpp>
#include <CosmicHex/Handheld/CardFace.hpp>
#include <CosmicHex/Handheld/FootButtons.hpp>
#include <CosmicHex/Handheld/HowToPlay.hpp>
#include <CosmicHex/Handheld/Palette.hpp>
#include <CosmicHex/Handheld/RecipePixels.hpp>

#include <ScratchPadd/Buttons/Buttons.hpp>
#include <ScratchPadd/Scene/TextWrap.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

namespace CosmicHex::Handheld {

namespace {
using Colour = ScratchPadd::Canvas::Colour;
using Kind = HowToPlay::Picture::Kind;
using Piece = HowToPlay::Piece;
constexpr Colour kBackground = Palette::kScreen;
const ScratchPadd::Buttons::Style kButtons{.face = {31, 42, 64, 255},
                                           .edge = {58, 74, 106, 255},
                                           .words = Palette::kWords,
                                           .focus = Palette::kHighlight};

// A DS's pixels, in proportion on a wider screen
float scaleOf(int width) { return static_cast<float>(width) / 256; }

HowToPlay::Picture piece(Piece which) {
  return {.kind = Kind::Piece, .which = static_cast<int>(which)};
}
HowToPlay::Picture face(Art::Face which, std::optional<Piece> over = std::nullopt) {
  return {.kind = Kind::Face, .which = static_cast<int>(which), .over = over};
}
HowToPlay::Picture icon(Art::Icon which) {
  return {.kind = Kind::Icon, .which = static_cast<int>(which)};
}
HowToPlay::Picture card(Art::Card which) {
  return {.kind = Kind::Card, .which = static_cast<int>(which)};
}
HowToPlay::Picture chip(int number) { return {.kind = Kind::Chip, .which = number}; }

std::string n(int number) { return std::to_string(number); }
std::string points(int number) { return n(number) + (number == 1 ? " point" : " points"); }

// (corners) The start, as the settings play it: the starting hand, the home
// colonies, the ships (in which order, and where), and the start move
HowToPlay::Page startPage(const Settings &s) {
  HowToPlay::Page page{"The start", {}};
  if (s.startCards > 0)
    page.lines.push_back(
        {card(Art::Card::Fuel), "Each player is dealt " + n(s.startCards) + " cards at random"});
  page.lines.push_back({piece(Piece::Colony), s.chooseHome
                                                  ? "In turn order, each picks a home and puts "
                                                    "their colony on a corner of it"
                                                  : "In turn order, each puts their colony on a "
                                                    "corner of their home"});
  page.lines.push_back(
      {piece(Piece::Ship),
       std::string(s.startShipsInReverse ? "Then in reverse order" : "Then in turn order") +
           (s.deepSpaceStart ? ", a ship on a corner touching no planet"
                             : ", a ship within " + n(s.startShipReach) + " edges of the colony")});
  if (s.deepSpaceStart)
    page.lines.push_back({face(Art::Face::FindFaceDown), "What the ship touches turns over"});
  if (s.startMove)
    page.lines.push_back(
        {face(Art::Face::FindFaceDown, Piece::Ship),
         "Then it moves at once: up to " + n(s.shipMove) + " edges" +
             (s.firstRoundBoost && s.boostMove > 0 ? ", " + n(s.boostMove) + " more for a fuel"
                                                   : "")});
  return page;
}
} // namespace

std::vector<HowToPlay::Page> HowToPlay::pagesFor(const Settings &s) {
  std::vector<Page> pages;
  pages.push_back({"The goal",
                   {{piece(Piece::Ship), "Fly your ships out to the planets"},
                    {piece(Piece::Station), "A ship settles by a planet: a station"},
                    {piece(Piece::Colony), "A station can grow into a colony"},
                    {chip(8), "Planets pay their stations when their number is rolled"},
                    {{},
                     "First to " + n(s.winPoints) + " points wins" +
                         (s.finishRound ? ", once the round is played out" : ""),
                     true}}});
  if (s.corners)
    pages.push_back(startPage(s));
  Page scoring{
      "Points",
      {{piece(Piece::Station), "Station: 1 point"}, {piece(Piece::Colony), "Colony: 2 points"}}};
  if (s.embargoPoints > 0)
    scoring.lines.push_back(
        {card(Art::Card::Enforcer), "Galactic Embargo: " + points(s.embargoPoints) +
                                        " for the most Enforcers played (" + n(s.embargoEnforcers) +
                                        "+)"});
  if (s.coreControlPoints > 0)
    scoring.lines.push_back(
        {face(Art::Face::PlanetCrystals),
         "Core Control: " + points(s.coreControlPoints) + " for the most stations in the core"});
  if (s.dominionPoints > 0)
    scoring.lines.push_back(
        {face(Art::Face::Home),
         "Imperial Dominion: " + points(s.dominionPoints) + " for the most colonies on old homes"});
  scoring.lines.push_back(
      {face(Art::Face::PlanetFaceDown),
       "Badges: 1 for each planet you turn over; " + n(s.badgesPerPoint) + " make a point"});
  scoring.lines.push_back(
      {card(Art::Card::CharterOccupier), "Charters: secret goals, scored once met and revealed"});
  pages.push_back(std::move(scoring));
  pages.push_back({"A turn",
                   {{icon(Art::Icon::Roll), "Roll the dice. Your home pays you first"},
                    {chip(6), "Each planet with the number pays: a station " + n(s.stationPays) +
                                  " card, a colony " + n(s.colonyPays)},
                    {icon(Art::Icon::Trade),
                     "Trade with players, or " + n(s.bankRate) + " of one for 1 with the bank"}}});
  pages.push_back({"A turn, then",
                   {{icon(Art::Icon::Build), "Build a ship, a station, a colony or a card"},
                    {icon(Art::Icon::Cards), "Play one action card a turn"},
                    {icon(Art::Icon::EndTurn), "End your turn: the next player rolls"}}});
  pages.push_back(
      {"Finds",
       {{face(Art::Face::FindFaceDown), "Fly a ship onto a hidden tile in deep space. Many hold "
                                        "nothing"},
        {face(Art::Face::FindSalvage),
         "Salvage: " + n(s.salvageResources) + " resources of your choice"},
        {face(Art::Face::FindRuins), "Ancient ruins: " + n(s.ruinsBadges) + " badges"},
        {face(Art::Face::FindOutpost),
         "Alien outpost: trade " + n(s.alienRate) + " for 1 with a ship beside it"},
        {face(Art::Face::FindPirates), "Pirate hideout: a card from each other player"}}});
  Page blockade{"The blockade",
                {{face(Art::Face::PlanetFuel, Piece::Blockade),
                  "Roll a 7, or play an Enforcer: move the blockade"},
                 {face(Art::Face::PlanetFuel), "Its planet pays nothing while it's there"},
                 {card(Art::Card::Minerals), "Take a card from a player beside it"}}};
  if (s.discardOver > 0)
    blockade.lines.push_back(
        {card(Art::Card::Crystals),
         "On a 7, holding over " + n(s.discardOver) + " cards? Give back half"});
  pages.push_back(std::move(blockade));
  return pages;
}

HowToPlay::Layout HowToPlay::layOut(const Page &page, int width, int height, TextMeasure measure) {
  const float k = scaleOf(width);
  Layout l;
  l.titleScale = width >= 300 ? 2.0f : 1.5f;
  l.titleMiddle = 5 * k + measure.lineHeight(l.titleScale) / 2;
  l.lineHeight = measure.lineHeight(1);
  const float top = 10 * k + measure.lineHeight(l.titleScale);
  const float bottom = FootButtons::backArea(width).y - 4 * k;
  const float margin = 8 * k;
  // (the pictures as big as a DS's 22 pixels, smaller, and then the gaps,
  // where a page needs the room)
  for (float picture = 22 * k, gap = 3 * k;; picture -= 2 * k) {
    if (picture < 14 * k) {
      picture = 14 * k;
      gap = 1 * k;
    }
    l.picture = picture;
    l.lineGap = 1 * k;
    l.rows.clear();
    float y = top;
    for (const Line &line : page.lines) {
      Row row;
      row.wordsLeft = line.picture.kind == Kind::None ? margin : margin + picture + 6 * k;
      row.words = ScratchPadd::Scene::wrapText(
          line.words, static_cast<float>(width) - row.wordsLeft - margin,
          [&](std::string_view words) { return measure.width(words, 1); });
      const float words =
          static_cast<float>(row.words.size()) * (l.lineHeight + l.lineGap) - l.lineGap;
      const float tall = std::max(line.picture.kind == Kind::None ? 0 : picture, words);
      row.picture = {margin, y + (tall - picture) / 2, picture, picture};
      row.wordsTop = y + (tall - words) / 2;
      l.rows.push_back(std::move(row));
      y += tall + gap;
    }
    l.bottom = y - gap;
    if (l.bottom <= bottom || gap <= 1 * k)
      return l;
  }
}

HowToPlay::HowToPlay(int width, int height)
    : width_(width), height_(height), pages_(pagesFor(Settings{})) {}

void HowToPlay::open(const Settings &settings) {
  pages_ = pagesFor(settings);
  page_ = 0;
  picturesFor_ = -1;
}

HowToPlay::Outcome HowToPlay::next() {
  if (page_ + 1 >= pages())
    return Outcome::Back; // (Done: back to the title)
  ++page_;
  return Outcome::None;
}

HowToPlay::Outcome HowToPlay::press(Key key) {
  switch (key) {
  case Key::Left:
    page_ = std::max(0, page_ - 1);
    return Outcome::None;
  case Key::Right:
    page_ = std::min(pages() - 1, page_ + 1);
    return Outcome::None;
  case Key::Confirm:
    return next();
  case Key::Back:
    return Outcome::Back;
  case Key::Up:
  case Key::Down:
    break;
  }
  return Outcome::None;
}

HowToPlay::Outcome HowToPlay::touch(int x, int y) {
  const auto inside = [x, y](const FootButtons::Area &area) {
    const auto fx = static_cast<float>(x), fy = static_cast<float>(y);
    return fx >= area.x && fx < area.x + area.width && fy >= area.y && fy < area.y + area.height;
  };
  if (inside(FootButtons::backArea(width_)))
    return Outcome::Back;
  if (inside(FootButtons::goArea(width_)))
    return next();
  if (inside(FootButtons::middleArea(width_)))
    return press(Key::Left);
  // (the page itself: its left half back a page, its right half on one)
  if (static_cast<float>(y) < FootButtons::backArea(width_).y)
    return press(x < width_ / 2 ? Key::Left : Key::Right);
  return Outcome::None;
}

void HowToPlay::drawPicture(ScratchPadd::Canvas &canvas, const Picture &picture,
                            const ChoiceScreens::Box &box, std::size_t row) {
  const std::vector<Colour> &sprite = pictures_[row];
  if (!sprite.empty()) {
    // (a card is narrower than its square: centred in it)
    const bool isCard = picture.kind == Kind::Card;
    const int w = isCard ? cards_.width() : picturesSize_;
    const int h = isCard ? cards_.height() : picturesSize_;
    canvas.blend(sprite, w, h,
                 static_cast<int>(std::lround(box.x + (box.w - static_cast<float>(w)) / 2)),
                 static_cast<int>(std::lround(box.y + (box.h - static_cast<float>(h)) / 2)));
  }
  const std::optional<Piece> shown =
      picture.kind == Kind::Piece ? std::optional(static_cast<Piece>(picture.which)) : picture.over;
  if (!shown)
    return;
  // The map's own piece, as it draws one on a hex this picture's size
  // (BoardPicture's look), yours in your colour, a ship pointing up
  const float s = box.w, cx = box.x + box.w / 2, cy = box.y + box.h / 2;
  const Colour mine = BoardColours::ofPlayer(0);
  const auto square = [&](float half, Colour colour) {
    canvas.fillRect(cx - half, cy - half, 2 * half, 2 * half, colour);
  };
  const auto dart = [&](float r, Colour colour) {
    const BoardPicture::Dart d = BoardPicture::dart({cx, cy}, r, BoardPicture::kHeadingSteps / 4);
    canvas.fillTriangle(d.nose.x, d.nose.y, d.left.x, d.left.y, d.right.x, d.right.y, colour);
  };
  switch (*shown) {
  case Piece::Station:
  case Piece::Colony: {
    const bool colony = *shown == Piece::Colony;
    const float half =
        std::round((colony ? BoardPicture::kColonyHalf : BoardPicture::kStationHalf) * s);
    square(half + 1, BoardPicture::kPieceEdge);
    square(half, mine);
    if (colony)
      square(std::round(BoardPicture::kColonyMiddle * s), BoardPicture::kPieceEdge);
    break;
  }
  case Piece::Ship:
    dart(BoardPicture::kShipReach * s + 1, BoardPicture::kPieceEdge);
    dart(BoardPicture::kShipReach * s, mine);
    break;
  case Piece::Blockade:
    dart(BoardPicture::kBlockadeReach * s * 0.8f + 2, BoardPicture::kBlockadeRim);
    dart(BoardPicture::kBlockadeReach * s * 0.8f, BoardColours::kBlockade);
    break;
  }
}

void HowToPlay::draw(ScratchPadd::Canvas &canvas, TextMeasure measure) {
  const float k = scaleOf(width_);
  const Page &page = shown();
  const Layout l = layOut(page, width_, height_, measure);
  // The page's pictures, drawn once as it's first shown at this size
  const int size = static_cast<int>(std::lround(l.picture));
  if (picturesFor_ != page_ || picturesSize_ != size) {
    picturesFor_ = page_;
    picturesSize_ = size;
    cards_ = CardSprites(
        std::max(1, static_cast<int>(static_cast<float>(size) / CardFace::kHeightPerWidth)));
    pictures_.assign(page.lines.size(), {});
    for (std::size_t i = 0; i < page.lines.size(); ++i) {
      const Picture &picture = page.lines[i].picture;
      switch (picture.kind) {
      case Kind::Face:
        pictures_[i] = recipePixels(Art::recipeOf(static_cast<Art::Face>(picture.which)), size);
        break;
      case Kind::Icon:
        pictures_[i] = recipePixels(Art::iconRecipeOf(static_cast<Art::Icon>(picture.which)), size);
        break;
      case Kind::Chip:
        pictures_[i] = recipePixels(Art::chipRecipeOf(picture.which), size);
        break;
      case Kind::Card:
        pictures_[i] = cards_.card(static_cast<Art::Card>(picture.which));
        break;
      case Kind::Piece:
      case Kind::None:
        break;
      }
    }
  }
  canvas.clear(kBackground);
  canvas.textCentred(static_cast<float>(width_) / 2, l.titleMiddle, page.title, Palette::kWords,
                     l.titleScale);
  canvas.text(static_cast<float>(width_) - 30 * k, l.titleMiddle - l.lineHeight / 2,
              std::to_string(page_ + 1) + "/" + std::to_string(pages()), Palette::kDimWords);
  for (std::size_t i = 0; i < l.rows.size(); ++i) {
    const Row &row = l.rows[i];
    drawPicture(canvas, page.lines[i].picture, row.picture, i);
    for (std::size_t w = 0; w < row.words.size(); ++w)
      canvas.text(row.wordsLeft, row.wordsTop + static_cast<float>(w) * (l.lineHeight + l.lineGap),
                  row.words[w], page.lines[i].stands ? Palette::kHighlight : Palette::kWords);
  }
  // Back to the title, a page back, and on (Done on the last), at the foot
  // as every screen has them
  const bool last = page_ + 1 >= pages();
  ScratchPadd::Buttons::Button previous{
      .id = IdPrevious, .area = FootButtons::middleArea(width_), .label = "<", .usable = page_ > 0};
  ScratchPadd::Buttons::Panel foot;
  foot.set({FootButtons::back(width_, IdBack), std::move(previous),
            FootButtons::go(width_, IdNext, last ? "Done" : "Next")});
  foot.setFocus(IdNext);
  foot.draw(canvas, kButtons);
}

} // namespace CosmicHex::Handheld
