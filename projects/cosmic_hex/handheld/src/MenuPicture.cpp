#include <CosmicHex/Handheld/FootButtons.hpp>
#include <CosmicHex/Handheld/MenuPicture.hpp>
#include <CosmicHex/Handheld/Palette.hpp>

#include <ScratchPadd/Scene/OverlayText.hpp>

#include <algorithm>
#include <cmath>

namespace CosmicHex::Handheld {

namespace {
using Colour = ScratchPadd::Scene::Colour;
constexpr Colour kBackground = Palette::kScreen;
constexpr Colour kButton = Palette::kRow;
constexpr Colour kEdge = Palette::kEdge;
constexpr Colour kChosen = Palette::kHighlight;
constexpr Colour kWords = Palette::kSoftWords;
constexpr Colour kPlay{42, 90, 58, 255};
namespace Scene = ScratchPadd::Scene;

// A line's letters' own width, unscaled
float textWidth(const std::string &text) { return Scene::Overlay::inkOf(text).width; }
} // namespace

MenuPicture::MenuPicture(int width, int height)
    : width_(width), height_(height), canvas_(width, height) {}

void MenuPicture::text(const std::string &words, float x, float y, float w, float h, float scale,
                       Colour colour, bool centred) {
  // Centred by the letters' own pixels (Overlay::inkOf, as the overlay's
  // textCentred), down always and across when asked
  if (centred) {
    canvas_.textCentred(x + w / 2, y + h / 2, words, colour, scale);
    return;
  }
  const Scene::Overlay::Ink ink = Scene::Overlay::inkOf(words, scale);
  canvas_.text(x, y + (h - ink.height) / 2 - ink.top, words, colour, scale);
}

void MenuPicture::draw(const StartMenu &menu) {
  canvas_.clear(kBackground);
  const float scale = width_ >= 300 ? 1.5f : 1.0f; // (the 3DS's wider screen: bigger words)
  // The arrows, and Back and Start at the foot, as panels of buttons
  // (ScratchPadd's Buttons): the focused one outlined. The rows' arrows
  // come first in the menu's buttons, so each is its own index in its panel
  const auto buttons = menu.buttons(width_, height_);
  std::vector<ScratchPadd::Buttons::Button> arrows, foot;
  std::optional<int> focused;
  std::vector<std::size_t> chosenArrows; // (both of the chosen row's: drawn after)
  for (std::size_t i = 0; i < buttons.size(); ++i) {
    const StartMenu::Button &button = buttons[i];
    const bool chosen =
        menu.focus() == button.row &&
        (button.step != 0 || (button.starts == StartMenu::Outcome::Back) == menu.backChosen());
    // (the foot's focus is one button: Back or Start; the chosen row's two
    // arrows are both marked, as either changes its value)
    const int id = static_cast<int>(i);
    if (chosen && button.step == 0)
      focused = id;
    else if (chosen && menu.changeable(button.row)) // (one that can't change: dimmed)
      chosenArrows.push_back(i);
    if (button.step == 0) {
      // (as every screen's foot has them: FootButtons)
      foot.push_back(button.starts == StartMenu::Outcome::Start
                         ? FootButtons::go(width_, id, "Start")
                         : FootButtons::back(width_, id));
      continue;
    }
    arrows.push_back({.id = id,
                      .area = {button.x, button.y, button.width, button.height},
                      .label = button.step < 0 ? "<" : ">",
                      .usable = menu.changeable(button.row)});
  }
  ScratchPadd::Buttons::Panel panel, footPanel;
  panel.set(std::move(arrows));
  footPanel.set(std::move(foot));
  footPanel.setFocus(focused);
  const ScratchPadd::Buttons::Style style{.face = kButton,
                                          .edge = kEdge,
                                          .words = kWords,
                                          .focus = kChosen,
                                          .labelScale = scale * 1.4f};
  panel.draw(canvas_, style);
  footPanel.draw(canvas_, {.face = kButton, .edge = kEdge, .words = kWords, .focus = kChosen});
  for (const std::size_t i : chosenArrows) {
    // (over the arrow's face, above its drop, where the panel drew it)
    const auto face = ScratchPadd::Buttons::Panel::faceOf(panel.buttons()[i], style, false);
    canvas_.outline(face.x, face.y, face.width, face.height, kChosen);
    canvas_.textCentred(face.x + face.width / 2, face.y + face.height / 2,
                        buttons[i].step < 0 ? "<" : ">", kChosen, scale * 1.4f);
  }
  // Each row's label (left) and value (between its arrows)
  for (int r = 0; r < static_cast<int>(StartMenu::Row::Start); ++r) {
    const auto row = static_cast<StartMenu::Row>(r);
    const StartMenu::Area area = menu.valueArea(row, width_, height_);
    const bool chosen = menu.focus() == row;
    // (a long label smaller, to end before its row's left arrow, at the
    // value's left less an arrow's width)
    const std::string label = menu.label(row);
    const float labelLeft = static_cast<float>(width_) * 0.05f;
    const float arrowLeft = area.x - static_cast<float>(width_) * StartMenu::kArrowWidth;
    const float labelFits = (arrowLeft - 4 - labelLeft) / textWidth(label);
    text(label, labelLeft, area.y, 0, area.height, std::min(scale, labelFits),
         chosen ? kChosen : kWords, false);
    // (a long value smaller, to fit between the arrows with a little room)
    const std::string value = menu.value(row);
    const float fits = (area.width - 14) / textWidth(value);
    text(value, area.x, area.y, area.width, area.height, std::min(scale, fits),
         chosen ? kChosen : kWords);
  }
}

void MenuPicture::draw(const ButtonMenu &menu, std::string_view note) {
  canvas_.clear(kBackground);
  const float scale = width_ >= 300 ? 1.6f : 1.2f;
  if (!note.empty())
    canvas_.textCentred(static_cast<float>(width_) / 2, static_cast<float>(height_) * 0.1f, note,
                        Palette::kHighlight);
  menu.panel(width_, height_, kPlay)
      .draw(
          canvas_,
          {.face = kButton, .edge = kEdge, .words = kWords, .focus = kChosen, .labelScale = scale});
}

} // namespace CosmicHex::Handheld
