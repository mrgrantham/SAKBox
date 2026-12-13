// FrameMeter.hpp - the DS's measuring build's readout (cosmic-hex-ds-watch-
// effects): what the board's frames cost while the effects are on, read off
// a real DS's screen, as melonDS doesn't model its caches and so can't say.
// Each drawn frame of the board gives its 3D's CPU time (Scene::FrameTimes:
// from beginFrame to the flush, less the overlay's shapes and words, which
// the DS's CPU draws, and not the wait for the refresh) and its polygons (Scene::FrameCounts, the
// DS's own counter); the time between frames drawn one after another is the frame's period (a DS
// draws at 60 a second, so 16.7 ms, or 33.4 when one was missed). Once a second the readout says
// the average and worst of that second and the worst since it began (or was started again), in a
// few short lines (Gregory, Game Engine Architecture 4th ed. vol. 1, 10.8, "In-Game Profiling":
// measured in the running game, on its own screen).
//
//   FrameMeter meter;
//   meter.drawn(now, times.cpu, counts.polygons);   // each frame the board's drawn
//   for (const std::string &line : meter.lines()) ...  // to show
//   meter.restart();                                // the worst forgotten
#pragma once

#include <algorithm>
#include <array>
#include <cstdio>
#include <optional>
#include <string>

namespace CosmicHex::Handheld {

class FrameMeter {
public:
  // Frames further apart than this weren't one after another (a still
  // board isn't drawn again on a DS): no period between them
  static constexpr double kGap = 0.25;
  // The DS's most polygons a frame
  static constexpr unsigned kMostPolygons = 2048;

  // A frame of the board drawn at `now` (seconds), its 3D taking `drawMs`
  // of the CPU and `polygons` polygons
  void drawn(double now, float drawMs, unsigned polygons) {
    if (!secondFrom_)
      secondFrom_ = now;
    second_.draw.add(drawMs);
    whole_.draw.add(drawMs);
    second_.polygons.add(static_cast<float>(polygons));
    whole_.polygons.add(static_cast<float>(polygons));
    if (last_ && now - *last_ < kGap) {
      const auto period = static_cast<float>((now - *last_) * 1000);
      second_.period.add(period);
      whole_.period.add(period);
    }
    last_ = now;
    if (now - *secondFrom_ >= 1) {
      shown_ = second_;
      shownWhole_ = whole_;
      second_ = {};
      secondFrom_ = now;
      ready_ = true;
    }
  }
  // The worst since now forgotten (the effects turned on or off)
  void restart() { *this = FrameMeter{}; }

  // Whether a second has been measured yet
  bool ready() const { return ready_; }
  // The readout: the last second's average and worst, then the worst since
  // the start ("3D ms 4.1 7.9 | 9.3": average, worst, worst ever)
  std::array<std::string, 3> lines() const {
    return {line("3D ms", shown_.draw, shownWhole_.draw, 1),
            line("frame ms", shown_.period, shownWhole_.period, 1),
            line("polys", shown_.polygons, shownWhole_.polygons, 0)};
  }
  // The worst ever seen of each, for tests
  float worstDraw() const { return whole_.draw.worst; }
  float worstPeriod() const { return whole_.period.worst; }
  unsigned worstPolygons() const { return static_cast<unsigned>(whole_.polygons.worst); }

private:
  struct Measure {
    float total = 0, worst = 0;
    int count = 0;
    void add(float value) {
      total += value;
      worst = std::max(worst, value);
      ++count;
    }
    float average() const { return count > 0 ? total / static_cast<float>(count) : 0; }
  };
  struct Measures {
    Measure draw, period, polygons;
  };

  static std::string line(const char *name, const Measure &second, const Measure &ever,
                          int decimals) {
    char text[48];
    if (second.count == 0) { // (none this second: a still board, one frame)
      std::snprintf(text, sizeof text, "%s - - | %.*f", name, decimals,
                    static_cast<double>(ever.worst));
      return text;
    }
    std::snprintf(text, sizeof text, "%s %.*f %.*f | %.*f", name, decimals,
                  static_cast<double>(second.average()), decimals,
                  static_cast<double>(second.worst), decimals, static_cast<double>(ever.worst));
    return text;
  }

  Measures second_, whole_, shown_, shownWhole_;
  std::optional<double> last_, secondFrom_;
  bool ready_ = false;
};

} // namespace CosmicHex::Handheld
