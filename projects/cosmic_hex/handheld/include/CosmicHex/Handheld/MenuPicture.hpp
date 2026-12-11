// MenuPicture.hpp - the start menu (StartMenu) drawn into pixels, for a
// console's touch screen, as BoardPicture draws the board: each row's label,
// its value between two arrow buttons, Play and Watch, the chosen row
// outlined. Text is the overlay's font (Font.hpp), drawn by its Canvas.
//
//   MenuPicture picture(320, 240);
//   picture.draw(menu);
//   picture.pixels()  // rows from the top (the canvas's pixels)
#pragma once

#include <CosmicHex/Handheld/ButtonMenu.hpp>
#include <CosmicHex/Handheld/StartMenu.hpp>
#include <ScratchPadd/Canvas/Canvas.hpp>

#include <ScratchPadd/Scene/Types.hpp>

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace CosmicHex::Handheld {

class MenuPicture {
public:
  MenuPicture(int width, int height);

  int width() const { return width_; }
  int height() const { return height_; }

  void draw(const StartMenu &menu);
  // The title's and the pause menu's buttons (a note above them, if any:
  // why a table between devices ended)
  void draw(const ButtonMenu &menu, std::string_view note = {});
  std::span<const ScratchPadd::Canvas::Pixel> pixels() const { return canvas_.pixels(); }

private:
  // `text` centred in a box, or from its left when `centred` is false
  void text(const std::string &text, float x, float y, float w, float h, float scale,
            ScratchPadd::Scene::Colour colour, bool centred = true);

  int width_, height_;
  ScratchPadd::Canvas canvas_;
};

} // namespace CosmicHex::Handheld
