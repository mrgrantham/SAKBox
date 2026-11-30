#include <CosmicHex/Handheld/FootButtons.hpp>
#include <CosmicHex/Handheld/StartMenu.hpp>

namespace CosmicHex::Handheld {

namespace {
constexpr int kRows = 6;
// The layout, as parts of the screen: a margin (each row's height from it;
// the arrows' width: StartMenu::kArrowWidth)
constexpr float kMargin = 0.05f;
// Where the left arrows start, in from the margin: room for the longest
// label ("Seat bonus") before them
constexpr float kLabels = 0.25f;

// Each board as players see it, by its code (boardChoices' names, the
// layouts' and the simulator's): a name, the code's letter first, and the
// code, easier to tell apart and remember than "R3" alone (the polish
// review's)
struct BoardTitle {
  std::string_view code, title;
};
constexpr std::array<BoardTitle, 11> kBoardTitles{{{"R3", "Ring (R3)"},
                                                   {"S5", "Square (S5)"},
                                                   {"K6", "Kite (K6)"},
                                                   {"K10", "Keel (K10)"},
                                                   {"K14", "Knot (K14)"},
                                                   {"WS2", "Wings (WS2)"},
                                                   {"FR1", "Fork (FR1)"},
                                                   {"FR3", "Fern (FR3)"},
                                                   {"FS1", "Fan (FS1)"},
                                                   {"T4", "Trio (T4)"},
                                                   {"T5", "Trident (T5)"}}};
} // namespace

std::string_view boardTitleOf(std::string_view code) {
  for (const BoardTitle &board : kBoardTitles)
    if (board.code == code)
      return board.title;
  return code;
}

StartMenu::StartMenu() : boards_(boardChoices(players_)) {}

std::array<int, kMaxPlayers> StartMenu::seatBonus() const {
  if (seatBonus_ && boards_[board_].hasSeatBonus())
    return boards_[board_].seatBonus;
  return {};
}

std::string StartMenu::label(Row row) const {
  switch (row) {
  case Row::Players:
    return "Players";
  case Row::Board:
    return "Board";
  case Row::End:
    return "End";
  case Row::SeatBonus:
    return "Seat bonus";
  case Row::Mode:
    return "Mode";
  case Row::Start:
    return "";
  }
  return "";
}

std::string StartMenu::value(Row row) const {
  switch (row) {
  case Row::Players:
    return players_ == 4 ? "4: you + 3 bots" : "3: you + 2 bots";
  case Row::Board: {
    std::string title(boardTitle());
    if (board_ == 0)
      title += ", default";
    return title;
  }
  case Row::End:
    return finishRound_ ? "finish the round" : "first to the target";
  case Row::SeatBonus:
    if (!boards_[board_].hasSeatBonus())
      return "not on this board";
    return seatBonus_ ? "later seats +1" : "off";
  case Row::Mode:
    return watching_ ? "watch the bots" : "you play";
  case Row::Start:
    return "";
  }
  return "";
}

void StartMenu::change(Row row, int step) {
  switch (row) {
  case Row::Players:
    players_ = players_ == 4 ? 3 : 4;
    boards_ = boardChoices(players_);
    board_ = 0; // (the new count's default)
    break;
  case Row::Board: {
    const std::size_t count = boards_.size();
    board_ = step > 0 ? (board_ + 1) % count : (board_ + count - 1) % count;
    break;
  }
  case Row::End:
    finishRound_ = !finishRound_;
    break;
  case Row::SeatBonus:
    if (boards_[board_].hasSeatBonus())
      seatBonus_ = !seatBonus_;
    break;
  case Row::Mode:
    watching_ = !watching_;
    break;
  case Row::Start:
    back_ = step < 0; // (Back at the left, Start at the right)
    break;
  }
}

StartMenu::Outcome StartMenu::press(Key key) {
  const int row = static_cast<int>(focus_);
  switch (key) {
  case Key::Up:
    focus_ = static_cast<Row>((row + kRows - 1) % kRows);
    return Outcome::None;
  case Key::Down:
    focus_ = static_cast<Row>((row + 1) % kRows);
    return Outcome::None;
  case Key::Left:
  case Key::Right:
    change(focus_, key == Key::Right ? 1 : -1);
    return Outcome::None;
  case Key::PreviousBoard:
  case Key::NextBoard:
    change(Row::Board, key == Key::NextBoard ? 1 : -1);
    return Outcome::None;
  case Key::Confirm:
    return focus_ == Row::Start && back_ ? Outcome::Back : Outcome::Start;
  case Key::Back:
    return Outcome::Back;
  }
  return Outcome::None;
}

std::vector<StartMenu::Button> StartMenu::buttons(int width, int height) const {
  const float w = static_cast<float>(width), h = static_cast<float>(height);
  const float rowHeight = (h * (1 - 2 * kMargin)) / kRows;
  const float left = w * kMargin, right = w * (1 - kMargin);
  std::vector<Button> out;
  for (int r = 0; r < kRows - 1; ++r) {
    const float y = h * kMargin + rowHeight * static_cast<float>(r) + rowHeight * 0.4f;
    const float height = rowHeight * 0.55f;
    const auto row = static_cast<Row>(r);
    out.push_back({row, -1, Outcome::None, left + w * kLabels, y, w * kArrowWidth, height});
    out.push_back({row, +1, Outcome::None, right - w * kArrowWidth, y, w * kArrowWidth, height});
  }
  // Back and Start where every screen has its Back and its go-ahead
  // (FootButtons: the user's, the setup had them the other way round)
  for (const auto &[outcome, area] : {std::pair{Outcome::Back, FootButtons::backArea(width)},
                                      std::pair{Outcome::Start, FootButtons::goArea(width)}})
    out.push_back({Row::Start, 0, outcome, area.x, area.y, area.width, area.height});
  return out;
}

bool StartMenu::changeable(Row row) const {
  return row != Row::SeatBonus || boards_[board_].hasSeatBonus();
}

StartMenu::Area StartMenu::valueArea(Row row, int width, int height) const {
  for (const Button &left : buttons(width, height))
    if (left.row == row && left.step == -1)
      for (const Button &right : buttons(width, height))
        if (right.row == row && right.step == +1)
          return {left.x + left.width, left.y, right.x - (left.x + left.width), left.height};
  return {};
}

StartMenu::Outcome StartMenu::touch(int x, int y, int width, int height) {
  const float fx = static_cast<float>(x), fy = static_cast<float>(y);
  for (const Button &button : buttons(width, height)) {
    if (fx < button.x || fx >= button.x + button.width || fy < button.y ||
        fy >= button.y + button.height)
      continue;
    focus_ = button.row;
    if (button.step != 0) {
      change(button.row, button.step);
      return Outcome::None;
    }
    back_ = button.starts == Outcome::Back;
    return button.starts;
  }
  return Outcome::None;
}

} // namespace CosmicHex::Handheld
