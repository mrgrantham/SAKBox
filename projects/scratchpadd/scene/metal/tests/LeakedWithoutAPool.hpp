// LeakedWithoutAPool.hpp - for tests: what Objective-C code leaves autoreleased
// for its caller's pool, which a C++ app hasn't got: what's autoreleased with
// no pool in place is never released. The Objective-C runtime says so of each
// such object while OBJC_DEBUG_MISSING_POOLS is YES (the test's BUILD target
// sets it), and this reads what it says.
#pragma once

#include <Metal/Metal.hpp>

#include <gtest/gtest.h>

#include <pthread.h>

#include <cstddef>
#include <functional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace ScratchPadd::Scene::Metal {

// What the runtime says is leaked for want of a pool on this thread while
// `use` runs, a line an object (Metal's own threads leak some of theirs, and
// aren't ours to mend). Two objects of the test's own are leaked after it: the
// runtime may hold back what it has to say of an object until the next, so the
// first has it say the last of `use`'s, and the second the first, which shows
// it's listening.
//
// The runtime has a pool of its own on this thread until Cocoa has started, and
// says nothing: open a first display, and call this once with nothing to do.
inline std::vector<std::string> leakedWithoutAPool(const std::function<void()> &use) {
  const auto written = [](const void *address) {
    std::ostringstream text;
    text << address;
    return text.str();
  };
  static std::set<std::string> ours; // (never released, so no other has their addresses)
  testing::internal::CaptureStderr();
  use();
  for (int i = 0; i < 2; ++i) {
    MTL::TextureDescriptor *leak = MTL::TextureDescriptor::alloc()->init();
    ours.insert(written(leak));
    leak->autorelease();
  }
  std::istringstream said(testing::internal::GetCapturedStderr());
  const std::string thisThread = "MISSING POOLS: (" + written(pthread_self()) + ") Object ";
  std::vector<std::string> leaked;
  bool listening = false;
  for (std::string line; std::getline(said, line);) {
    const std::size_t at = line.find(thisThread);
    if (at == std::string::npos)
      continue;
    std::istringstream rest(line.substr(at + thisThread.size()));
    std::string address;
    rest >> address;
    if (ours.contains(address))
      listening = true;
    else
      leaked.push_back(line);
  }
  if (!listening)
    leaked.emplace_back("the runtime isn't listening");
  return leaked;
}

} // namespace ScratchPadd::Scene::Metal
