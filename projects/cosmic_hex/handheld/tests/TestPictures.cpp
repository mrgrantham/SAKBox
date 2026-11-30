#include "TestPictures.hpp"

#include <cstdlib>
#include <fstream>

namespace CosmicHex::Handheld::TestPictures {

void writePixels(std::span<const ScratchPadd::Scene::Colour> pixels, int width, int height,
                 const std::string &name) {
  const char *dir = std::getenv("TEST_UNDECLARED_OUTPUTS_DIR");
  if (!dir)
    return;
  std::ofstream out(std::string(dir) + "/" + name, std::ios::binary);
  out << "P6\n" << width << " " << height << "\n255\n";
  for (const auto &c : pixels) // (the bytes themselves: PPM's binary form)
    out.put(static_cast<char>(c.r)).put(static_cast<char>(c.g)).put(static_cast<char>(c.b));
}

const ScratchPadd::Scene::Font &consoleFont(int width) {
  constexpr int kDsWidth = 256;
  return width <= kDsWidth ? ScratchPadd::Scene::Font::silkscreen()
                           : ScratchPadd::Scene::Font::orbitron();
}

} // namespace CosmicHex::Handheld::TestPictures
