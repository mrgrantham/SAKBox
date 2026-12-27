// Pool.hpp - an autorelease pool, for the Metal backend's own calls and for
// desktop code that calls Metal itself (debug_ui's ImGui)
#pragma once

#include <Foundation/Foundation.hpp>

namespace ScratchPadd::Scene::Metal {

// An autorelease pool for as long as it's in scope. Metal hands back much of
// what it makes (a frame's command buffer, its passes, a string) already
// autoreleased, and a C++ app has no pool of its own to release it, so it
// would never go. Each call that makes such things opens one of these first;
// what's kept past the call is retained.
class Pool {
public:
  Pool() : pool_(NS::AutoreleasePool::alloc()->init()) {}
  ~Pool() { pool_->release(); }
  Pool(const Pool &) = delete;
  Pool &operator=(const Pool &) = delete;

private:
  NS::AutoreleasePool *pool_;
};

} // namespace ScratchPadd::Scene::Metal
