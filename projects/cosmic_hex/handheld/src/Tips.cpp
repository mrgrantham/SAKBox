#include <CosmicHex/Handheld/DesignScale.hpp>
#include <CosmicHex/Handheld/Palette.hpp>
#include <CosmicHex/Handheld/Tips.hpp>

#include <ScratchPadd/Scene/TextWrap.hpp>

#include <algorithm>
#include <cstddef>

namespace CosmicHex::Handheld {

namespace {
constexpr std::array<std::string_view, kTips.size()> kNames{"roll", "build", "trade", "find",
                                                            "card"};
constexpr std::string_view kClose = "A or touch: OK";
// The panel's own colours: the board's band, edged in the moments' amber
constexpr ScratchPadd::Canvas::Colour kPanel{10, 15, 26, 255};
} // namespace

TipWords wordsOf(Tip tip) {
  switch (tip) {
  case Tip::Roll:
    return {"YOUR ROLL", "Touch Roll or press A. Each planet with the number rolled pays the "
                         "stations and colonies on it."};
  case Tip::Build:
    return {"YOU CAN BUILD", "Touch Build: a ship to explore, a station or a colony for points, "
                             "or a card."};
  case Tip::Trade:
    return {"TRADING", "Give cards for cards: offer a player a deal, or trade with the bank."};
  case Tip::Find:
    return {"A FIND", "A ship turned over a tile in deep space. Finds give cards, badges or a "
                      "place to trade."};
  case Tip::Card:
    return {"A CARD PLAYED", "Action cards act once, one a turn. Charters are secret goals, "
                             "scored once revealed."};
  }
  return {};
}

std::string_view nameOf(Tip tip) { return kNames[static_cast<std::size_t>(tip)]; }

void Tips::setOn(bool on) {
  if (on && !on_)
    seen_ = 0;
  on_ = on;
}

bool Tips::take(Tip tip) {
  if (!on_ || seen(tip))
    return false;
  seen_ = static_cast<std::uint8_t>(seen_ | bitOf(tip));
  return true;
}

std::string Tips::word() const {
  if (!on_)
    return "Off";
  std::string word = "On";
  for (const Tip tip : kTips)
    if (seen(tip))
      word += " " + std::string(nameOf(tip));
  return word;
}

Tips Tips::from(std::string_view word) {
  Tips tips;
  if (word == "Off") {
    tips.on_ = false;
    return tips;
  }
  if (!word.starts_with("On"))
    return tips;
  for (const Tip tip : kTips) {
    const std::string name = " " + std::string(nameOf(tip));
    for (std::size_t at = word.find(name); at != std::string_view::npos;
         at = word.find(name, at + 1))
      if (at + name.size() == word.size() || word[at + name.size()] == ' ')
        tips.seen_ = static_cast<std::uint8_t>(tips.seen_ | bitOf(tip));
  }
  return tips;
}

std::vector<Tip> tipMoments(const TableSnapshot &snapshot, bool yourRollWaits) {
  using Kind = Action::Kind;
  std::vector<Tip> moments;
  if (yourRollWaits)
    moments.push_back(Tip::Roll);
  const bool canBuild = snapshot.yourMove && snapshot.state.phase == Phase::Main &&
                        std::ranges::any_of(snapshot.moves, [](const Action &move) {
                          return move.kind == Kind::BuildShip || move.kind == Kind::Settle ||
                                 move.kind == Kind::BuildColony || move.kind == Kind::BuyContract;
                        });
  if (canBuild)
    moments.push_back(Tip::Build);
  bool find = false, card = false;
  for (const TableGame::Played &played : snapshot.played) {
    const Kind kind = played.action.kind;
    find = find || kind == Kind::RevealFind;
    card = card || kind == Kind::PlayEnforcer || kind == Kind::PlayCartel ||
           kind == Kind::PlayShipyard || kind == Kind::PlaySupplyDrop ||
           kind == Kind::RevealContract;
  }
  if (find)
    moments.push_back(Tip::Find);
  if (card)
    moments.push_back(Tip::Card);
  return moments;
}

TipLayout tipLayout(Tip tip, int width, int height, TextMeasure measure) {
  const float k = designScale(width);
  TipLayout l;
  l.x = 16 * k;
  l.w = static_cast<float>(width) - 32 * k;
  // (under the top corners' buttons, a DS's 26 pixels down; a 3DS's screen
  // is no taller for its width)
  l.y = std::min(30 * k, static_cast<float>(height) * 0.16f);
  const float margin = 6 * k, gap = 2 * k;
  l.lineHeight = measure.lineHeight(1);
  l.titleMiddle = l.y + margin + l.lineHeight / 2;
  l.lines =
      ScratchPadd::Scene::wrapText(wordsOf(tip).words, l.w - 2 * margin,
                                   [&](std::string_view line) { return measure.width(line, 1); });
  l.linesTop = l.y + margin + l.lineHeight + 2 * gap;
  const float linesBottom =
      l.linesTop + static_cast<float>(l.lines.size()) * (l.lineHeight + gap) - gap;
  l.closeMiddle = linesBottom + 2 * gap + l.lineHeight / 2;
  l.h = l.closeMiddle + l.lineHeight / 2 + margin - l.y;
  return l;
}

void drawTip(ScratchPadd::Canvas &canvas, Tip tip, TextMeasure measure) {
  const TipLayout l = tipLayout(tip, canvas.width(), canvas.height(), measure);
  const float k = designScale(canvas.width());
  canvas.fillRect(l.x, l.y, l.w, l.h, kPanel);
  canvas.outline(l.x, l.y, l.w, l.h, Palette::kHighlight, 1);
  const float middle = l.x + l.w / 2;
  canvas.textCentred(middle, l.titleMiddle, wordsOf(tip).title, Palette::kHighlight);
  for (std::size_t i = 0; i < l.lines.size(); ++i)
    canvas.text(l.x + 6 * k, l.linesTop + static_cast<float>(i) * (l.lineHeight + 2 * k),
                l.lines[i], Palette::kWords);
  canvas.textCentred(middle, l.closeMiddle, kClose, Palette::kDimWords);
}

} // namespace CosmicHex::Handheld
