#include <CosmicHex/Handheld/DesignScale.hpp>
#include <CosmicHex/Handheld/FootButtons.hpp>
#include <CosmicHex/Handheld/LobbyScreen.hpp>
#include <CosmicHex/Handheld/Palette.hpp>
#include <CosmicHex/Handheld/StartMenu.hpp>
#include <ScratchPadd/Scene/Overlay.hpp>

#include <algorithm>
#include <cctype>
#include <utility>

namespace CosmicHex::Handheld {

namespace {
// The seats' rows and the choices', a DS's pixels down: each list's first
// top and from one to the next; across, where the choices' buttons start
constexpr float kFirstSeat = 66, kSeatStep = 12, kFirstChoice = 116, kChoiceStep = 16,
                kChoiceLeft = 112, kChoiceWidth = 128, kChoiceHeight = 14;
constexpr std::array<const char *, 3> kChoiceLabels{"Players", "Board", "If one drops"};

std::string upper(std::string text) {
  std::ranges::transform(text, text.begin(),
                         [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
  return text;
}
} // namespace

LobbyScreen::LobbyScreen(int width, int /*height*/) : width_(width) { setButtons(); }

void LobbyScreen::show(const TableLobby &lobby, bool hosting, std::string code, std::string address,
                       std::string problem) {
  const bool fresh = hosting != hosting_ || lobby_.people.empty();
  lobby_ = chosen_ = lobby;
  hosting_ = hosting;
  code_ = std::move(code);
  address_ = std::move(address);
  problem_ = std::move(problem);
  const auto focus = buttons_.focus();
  setButtons();
  buttons_.setFocus(fresh || !focus ? (hosting_ ? IdStart : IdLeave) : *focus);
}

float LobbyScreen::seatTop(int seat) const {
  return (kFirstSeat + kSeatStep * static_cast<float>(seat)) * static_cast<float>(width_) / 256;
}

float LobbyScreen::choiceTop(int row) const {
  return (kFirstChoice + kChoiceStep * static_cast<float>(row)) * static_cast<float>(width_) / 256;
}

void LobbyScreen::setButtons() {
  const float k = designScale(width_);
  std::vector<ScratchPadd::Buttons::Button> buttons;
  // (the host's choices, a button each, stepping through them; Leave and
  // Start where every screen has them: FootButtons)
  if (hosting_) {
    const std::array<std::string, 3> values{std::to_string(chosen_.players) + " players",
                                            std::string(boardTitleOf(chosen_.board)),
                                            dropOutWords(chosen_.botAfterSeconds)};
    for (int row = 0; row < 3; ++row)
      buttons.push_back(
          {.id = IdPlayers + row,
           .area = {kChoiceLeft * k, choiceTop(row), kChoiceWidth * k, kChoiceHeight * k},
           .label = values[static_cast<std::size_t>(row)]});
  }
  buttons.push_back(FootButtons::back(width_, IdLeave, "Leave"));
  if (hosting_)
    buttons.push_back(FootButtons::go(width_, IdStart, "Start"));
  buttons_.set(std::move(buttons));
}

void LobbyScreen::step(int id) {
  if (id == IdPlayers) {
    // (2 to 4, never fewer than are in; the board the first for the count)
    const int fewest = std::max(2, static_cast<int>(lobby_.people.size()));
    chosen_.players = chosen_.players >= kMaxPlayers ? fewest : chosen_.players + 1;
    chosen_.board = boardChoices(chosen_.players).front().name;
  } else if (id == IdBoard) {
    const std::vector<NamedBoard> boards = boardChoices(chosen_.players);
    const auto at = std::ranges::find(boards, chosen_.board, &NamedBoard::name);
    const auto next = at == boards.end() || at + 1 == boards.end() ? 0 : at - boards.begin() + 1;
    chosen_.board = boards[static_cast<std::size_t>(next)].name;
  } else if (id == IdDropOut) {
    const auto at = std::ranges::find(kBotAfterChoices, chosen_.botAfterSeconds);
    chosen_.botAfterSeconds = at == kBotAfterChoices.end() || at + 1 == kBotAfterChoices.end()
                                  ? kBotAfterChoices.front()
                                  : *(at + 1);
  }
}

LobbyScreen::Outcome LobbyScreen::press(Key key, double now) {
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
    return Outcome::Leave;
  case Key::Done:
    return hosting_ ? Outcome::Start : Outcome::None;
  case Key::Confirm:
    if (const auto focused = buttons_.focus()) {
      buttons_.press(*focused, now);
      if (*focused == IdLeave)
        return Outcome::Leave;
      if (*focused == IdStart)
        return Outcome::Start;
      step(*focused);
      setButtons();
      buttons_.setFocus(focused);
      buttons_.press(*focused, now);
      return Outcome::Chose;
    }
    break;
  }
  return Outcome::None;
}

LobbyScreen::Outcome LobbyScreen::touch(int x, int y, double now) {
  const auto touched = buttons_.at(x, y);
  if (!touched)
    return Outcome::None;
  buttons_.setFocus(touched);
  return press(Key::Confirm, now);
}

std::string LobbyScreen::lineOverCode() const {
  return problem_.empty() ? "Others join with this code" : "No one can join yet: " + problem_;
}

void LobbyScreen::draw(ScratchPadd::Canvas &canvas, double now) {
  const float k = designScale(width_), middle = static_cast<float>(width_) / 2;
  const float big = k >= 1.2f ? 2.5f : 2;
  canvas.clear(Palette::kSpace);
  const std::string host = lobby_.people.empty() ? std::string("the host") : lobby_.people.front();
  // The host's code, big, for the others to type; or whose table this is
  if (hosting_) {
    canvas.textCentred(middle, 10 * k, "YOUR TABLE", Palette::kWords, big);
    canvas.textCentred(middle, 25 * k, lineOverCode(),
                       problem_.empty() ? Palette::kDimWords : Palette::kHighlight);
    canvas.textCentred(middle, 39 * k, code_, Palette::kHighlight, big + 0.5f);
    canvas.textCentred(middle, 54 * k, "at " + address_, Palette::kSoftWords);
  } else {
    canvas.textCentred(middle, 10 * k, upper(host) + "'S TABLE", Palette::kWords, big);
    canvas.textCentred(middle, 27 * k, "Waiting for " + host + " to start", Palette::kSoftWords);
    canvas.textCentred(middle, 39 * k, "code " + code_ + " at " + address_, Palette::kDimWords);
  }
  // Who's in, a bot in each seat left; the roll orders everyone at the start
  for (int seat = 0; seat < lobby_.players; ++seat) {
    const float top = seatTop(seat);
    canvas.text(16 * k, top, std::to_string(seat + 1), Palette::kDimWords);
    if (seat < static_cast<int>(lobby_.people.size())) {
      const std::string &name = lobby_.people[static_cast<std::size_t>(seat)];
      canvas.text(30 * k, top, name, Palette::kWords);
      const std::string note = seat == lobby_.you ? (seat == 0 ? "(host, you)" : "(you)")
                               : seat == 0        ? "(host)"
                                                  : "";
      if (!note.empty())
        canvas.text(30 * k + ScratchPadd::Scene::Overlay::textWidth(name + " "), top, note,
                    Palette::kDimWords);
    } else {
      canvas.text(30 * k, top, "a bot", Palette::kDimWords);
    }
  }
  canvas.text(160 * k, seatTop(0), "The roll orders", Palette::kDimWords);
  canvas.text(160 * k, seatTop(1), "everyone at", Palette::kDimWords);
  canvas.text(160 * k, seatTop(2), "the start", Palette::kDimWords);
  // The table's choices: the host's to change, the others' to see
  const std::array<std::string, 3> values{std::to_string(lobby_.players) + " players",
                                          std::string(boardTitleOf(lobby_.board)),
                                          dropOutWords(lobby_.botAfterSeconds)};
  for (int row = 0; row < 3; ++row) {
    const float top = choiceTop(row);
    canvas.text(16 * k, top + 3 * k, kChoiceLabels[static_cast<std::size_t>(row)], Palette::kWords);
    if (!hosting_)
      canvas.text((kChoiceLeft + 6) * k, top + 3 * k, values[static_cast<std::size_t>(row)],
                  Palette::kSoftWords);
  }
  buttons_.setTime(now);
  buttons_.draw(canvas, FootButtons::kMenuButtons);
}

} // namespace CosmicHex::Handheld
