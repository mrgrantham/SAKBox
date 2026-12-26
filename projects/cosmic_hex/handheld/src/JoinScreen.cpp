#include <CosmicHex/Handheld/DesignScale.hpp>
#include <CosmicHex/Handheld/FootButtons.hpp>
#include <CosmicHex/Handheld/JoinScreen.hpp>
#include <CosmicHex/Handheld/Palette.hpp>
#include <CosmicHex/Handheld/TextMeasure.hpp>

#include <ScratchPadd/Scene/TextWrap.hpp>

#include <algorithm>
#include <cctype>
#include <utility>

namespace CosmicHex::Handheld {

namespace {
// A DS's pixels: the list's heading and its first row, from one row to the
// next and each row's height; the fields' labels, their boxes below them,
// the code's box and the address's beside it; where it's got, and the middle
// of the room for it if it takes more than a line
constexpr float kListTop = 28, kFirstRow = 38, kRowStep = 20, kRowHeight = 18, kFieldsTop = 102,
                kFieldHeight = 22, kFieldLeft = 16, kCodeWidth = 56, kAddressLeft = 80,
                kAddressWidth = 160, kStatusTop = 144, kStatusMiddle = 151;

std::string upper(std::string text) {
  std::ranges::transform(text, text.begin(),
                         [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
  return text;
}

// A table's row: whose, and how many are in of its seats; or why it can't
// be joined
std::string rowWords(const TableNearby &table) {
  if (!table.sameRules)
    return table.host + " (another version)";
  if (table.full())
    return table.host + " (full)";
  return table.host + " (" + std::to_string(table.people) + " of " + std::to_string(table.players) +
         ")";
}
} // namespace

JoinScreen::JoinScreen(int width, int height) : width_(width), height_(height) { setButtons(); }

void JoinScreen::open(std::string code, std::string address) {
  code_ = upper(std::move(code));
  address_ = std::move(address);
  port_ = 0;
  refused_.clear();
  looking_ = false;
  nearby_.clear();
  picked_.reset();
  page_ = 0;
  keyboard_.reset();
  setButtons();
  buttons_.setFocus(ready() ? IdJoin : code_.empty() ? IdCode : IdAddress);
}

void JoinScreen::setNearby(std::vector<TableNearby> tables) {
  nearby_ = std::move(tables);
  if (page_ >= pages())
    page_ = pages() - 1;
  setButtons();
}

std::optional<TableNearby> JoinScreen::picked() const {
  for (const TableNearby &table : nearby_)
    if (picked_ == table.id)
      return table;
  return std::nullopt;
}

std::size_t JoinScreen::pages() const {
  return std::max<std::size_t>(1, (nearby_.size() + kRowsShown - 1) / kRowsShown);
}

void JoinScreen::setLooking(bool looking) {
  looking_ = looking;
  if (looking)
    refused_.clear();
}

void JoinScreen::setRefused(std::string why) {
  refused_ = std::move(why);
  looking_ = false;
}

void JoinScreen::setButtons() {
  const float k = designScale(width_);
  const float fieldTop = (kFieldsTop + 10) * k;
  std::vector<ScratchPadd::Buttons::Button> buttons;
  // (each table shown a row, picked by a touch; one that can't be joined
  // dimmed, its words saying why; the picked one outlined, as anything
  // chosen is)
  for (std::size_t row = 0; row < kRowsShown; ++row) {
    const std::size_t index = page_ * kRowsShown + row;
    if (index >= nearby_.size())
      break;
    const TableNearby &table = nearby_[index];
    buttons.push_back(
        {.id = IdTable + static_cast<int>(row),
         .area = {kFieldLeft * k, (kFirstRow + kRowStep * static_cast<float>(row)) * k, 224 * k,
                  kRowHeight * k},
         .label = rowWords(table),
         .usable = table.canJoin(),
         .on = picked_ == table.id});
  }
  if (nearby_.size() > kRowsShown)
    buttons.push_back(
        {.id = IdMore, .area = {196 * k, (kListTop - 3) * k, 44 * k, 12 * k}, .label = "More"});
  // (each field a button: touched, the keyboard types it)
  buttons.push_back({.id = IdCode,
                     .area = {kFieldLeft * k, fieldTop, kCodeWidth * k, kFieldHeight * k},
                     .label = code_.empty() ? std::string("----") : code_});
  buttons.push_back({.id = IdAddress,
                     .area = {kAddressLeft * k, fieldTop, kAddressWidth * k, kFieldHeight * k},
                     .label = address_.empty() ? std::string("type it") : address_});
  buttons.push_back(FootButtons::back(width_, IdBack));
  buttons.push_back(FootButtons::go(width_, IdJoin, "Join", ready()));
  buttons_.set(std::move(buttons));
}

// A table picked: where it is (and its code, if it says), then the code to
// type, or Join
JoinScreen::Outcome JoinScreen::pick(std::size_t index, double now) {
  if (index >= nearby_.size())
    return Outcome::None;
  const TableNearby &table = nearby_[index];
  const int id = IdTable + static_cast<int>(index % kRowsShown);
  if (!table.canJoin()) {
    buttons_.press(id, now,
                   table.sameRules ? "That table is full"
                                   : "Another version of Cosmic Hex: update both to play");
    return Outcome::None;
  }
  buttons_.press(id, now);
  picked_ = table.id;
  address_ = table.address;
  port_ = table.port;
  if (!table.code.empty())
    code_ = upper(table.code);
  refused_.clear();
  setButtons();
  buttons_.setFocus(ready() ? IdJoin : IdCode);
  return Outcome::Picked;
}

void JoinScreen::typed() {
  if (!keyboard_ || keyboard_->outcome() != ScratchPadd::OnScreenKeyboard::Outcome::Done)
    return;
  std::string typed = keyboard_->text();
  keyboard_.reset();
  if (typingField_ == IdCode) {
    code_ = upper(std::move(typed));
  } else if (typed != address_) {
    address_ = std::move(typed);
    port_ = 0; // (an address typed: the usual port, no table picked)
    picked_.reset();
  }
  refused_.clear();
  setButtons();
  buttons_.setFocus(ready() ? IdJoin : typingField_ == IdCode ? IdAddress : IdCode);
}

JoinScreen::Outcome JoinScreen::press(Key key, double now) {
  if (keyboard_) {
    keyboard_->press(key, now);
    typed();
    return Outcome::None;
  }
  using Direction = ScratchPadd::Buttons::Direction;
  switch (key) {
  case Key::Up:
    buttons_.move(Direction::Up);
    break;
  case Key::Down:
    buttons_.move(Direction::Down);
    break;
  case Key::Left:
    buttons_.move(Direction::Left);
    break;
  case Key::Right:
    buttons_.move(Direction::Right);
    break;
  case Key::Back:
    return Outcome::Back;
  case Key::Done:
    return ready() && !looking_ ? Outcome::Join : Outcome::None;
  case Key::Confirm:
    if (const auto focused = buttons_.focus()) {
      if (*focused >= IdTable && *focused < IdTable + static_cast<int>(kRowsShown)) {
        if (looking_)
          break; // (the fields are kept while it looks)
        return pick(page_ * kRowsShown + static_cast<std::size_t>(*focused - IdTable), now);
      }
      buttons_.press(*focused, now);
      if (*focused == IdBack)
        return Outcome::Back;
      if (*focused == IdJoin)
        return ready() && !looking_ ? Outcome::Join : Outcome::None;
      if (*focused == IdMore) {
        page_ = (page_ + 1) % pages();
        setButtons();
        buttons_.setFocus(IdMore);
        break;
      }
      if (looking_)
        break;
      typingField_ = *focused;
      const bool code = typingField_ == IdCode;
      keyboard_.emplace(code ? code_ : address_, code ? kCodeLetters : kLongestAddress,
                        ScratchPadd::OnScreenKeyboard::Keys::WithDigits);
      keyboard_->layOut(width_, height_);
    }
    break;
  }
  return Outcome::None;
}

JoinScreen::Outcome JoinScreen::touch(int x, int y, double now) {
  if (keyboard_) {
    keyboard_->touch(x, y, now);
    typed();
    return Outcome::None;
  }
  const auto touched = buttons_.at(x, y);
  if (!touched)
    return Outcome::None;
  buttons_.setFocus(touched);
  return press(Key::Confirm, now);
}

// Where it's got: looking for the table, or why the host refused it
std::vector<JoinScreen::StatusLine> JoinScreen::statusLines() const {
  const float k = designScale(width_);
  const std::string status = looking_            ? "Looking for the table at " + address_ + "..."
                             : !refused_.empty() ? "The host said: " + refused_
                                                 : std::string();
  if (status.empty())
    return {};
  const TextMeasure measure;
  const std::vector<std::string> words =
      ScratchPadd::Scene::wrapText(status, static_cast<float>(width_) - 8 * k,
                                   [&](std::string_view line) { return measure.width(line, 1); });
  // (more than one: in the middle of the room there is)
  const float middle = (words.size() > 1 ? kStatusMiddle : kStatusTop) * k;
  const float first = middle - static_cast<float>(words.size() - 1) / 2 * measure.lineHeight(1);
  std::vector<StatusLine> lines;
  lines.reserve(words.size());
  for (const std::string &line : words)
    lines.push_back({.words = line,
                     .middle = first + static_cast<float>(lines.size()) * measure.lineHeight(1)});
  return lines;
}

void JoinScreen::draw(ScratchPadd::Canvas &canvas, double now) {
  if (keyboard_) {
    keyboard_->draw(canvas, {.keys = FootButtons::kMenuButtons}, now);
    return;
  }
  const float k = designScale(width_), middle = static_cast<float>(width_) / 2;
  canvas.clear(Palette::kSpace);
  canvas.textCentred(middle, 12 * k, "JOIN A GAME", Palette::kWords, k >= 1.2f ? 2.5f : 2);
  // The tables nearby, a few at a time; none yet, still listening
  std::string heading = "Tables nearby";
  if (nearby_.size() > kRowsShown) {
    const std::size_t first = page_ * kRowsShown + 1,
                      last = std::min(nearby_.size(), first + kRowsShown - 1);
    heading += ": " + std::to_string(first) + "-" + std::to_string(last) + " of " +
               std::to_string(nearby_.size());
  }
  canvas.text(kFieldLeft * k, kListTop * k, heading, Palette::kDimWords);
  if (nearby_.empty()) {
    canvas.textCentred(middle, (kFirstRow + 12) * k, "Listening for tables...",
                       Palette::kSoftWords);
    canvas.textCentred(middle, (kFirstRow + 26) * k, "or type the code and address",
                       Palette::kDimWords);
  }
  canvas.text(kFieldLeft * k, kFieldsTop * k, "Code", Palette::kDimWords);
  canvas.text(kAddressLeft * k, kFieldsTop * k, "The host's address", Palette::kDimWords);
  for (const StatusLine &line : statusLines())
    canvas.textCentred(middle, line.middle, line.words,
                       refused_.empty() ? Palette::kSoftWords : Palette::kHighlight);
  buttons_.setTime(now);
  buttons_.draw(canvas, FootButtons::kMenuButtons);
}

bool JoinScreen::pressing(double now) const {
  return keyboard_ ? keyboard_->pressing(now) : buttons_.pressing(now);
}

} // namespace CosmicHex::Handheld
