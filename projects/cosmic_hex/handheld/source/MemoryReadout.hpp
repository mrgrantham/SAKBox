// MemoryReadout.hpp - memory, measured (measuring before optimising,
// Gregory 10.9): with the counting allocator in the build, every 2 seconds
// the heap and the allocations a second, logged (a debug build's log) and,
// in the -watch builds, shown on the stage
#pragma once

#include "AppBasics.hpp"

#include <ScratchPadd/MemoryStats.hpp>

#include <optional>
#include <string>

namespace CosmicHex::Handheld::App {

class MemoryReadout {
public:
  // Each frame: measured again once 2 seconds have passed
  void update();
  // The heap: used, free and in how many pieces, the room left, and the
  // allocations a second
  const std::string &line() const { return line_; }
  // The three padds allocating most, each with its allocations a second
  const std::string &busiest() const { return busiest_; }
  // Each measured thread's stack, the most it has used (a debug build on a
  // DS: StackDepth), as "TablePadd 5.1/8K ..."; or ""
  const std::string &stacks() const { return stacks_; }

private:
  std::optional<ScratchPadd::MemoryStats::Reader> reader_;
  Clock::time_point at_;
  std::string line_, busiest_, stacks_;
};

} // namespace CosmicHex::Handheld::App
