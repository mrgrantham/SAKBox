#include <CosmicHex/Handheld/DesignScale.hpp>
#include <CosmicHex/Handheld/Palette.hpp>
#include <CosmicHex/Handheld/PassScreen.hpp>

#include <string>

namespace CosmicHex::Handheld {

void drawPassScreen(ScratchPadd::Canvas &canvas, std::string_view name,
                    ScratchPadd::Canvas::Colour colour) {
  const auto width = static_cast<float>(canvas.width());
  const float k = designScale(width), middle = width / 2;
  const float big = k >= 1.2f ? 3.5f : 3;
  canvas.clear(Palette::kScreen);
  // (a band in their colour across the middle, the name over it)
  canvas.fillRect(0, 70 * k, width, 52 * k, Palette::kRow);
  canvas.fillRect(0, 70 * k, width, 2 * k, colour);
  canvas.fillRect(0, 120 * k, width, 2 * k, colour);
  canvas.textCentred(middle, 40 * k, "PASS THE CONSOLE TO", Palette::kSoftWords,
                     k >= 1.2f ? 2.0f : 1.5f);
  canvas.textCentred(middle, 86 * k, name, colour, big);
  canvas.textCentred(middle, 140 * k, "Everyone else, look away.", Palette::kDimWords);
  canvas.textCentred(middle, 158 * k, std::string(name) + ": touch the screen or press A",
                     Palette::kWords);
}

} // namespace CosmicHex::Handheld
