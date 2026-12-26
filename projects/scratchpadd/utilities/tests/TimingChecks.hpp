// TimingChecks.hpp - for tests of how long something takes, or how often it
// comes, on a machine that may be busy with others.
#pragma once

#include <gtest/gtest.h>

#include <functional>

namespace ScratchPadd {

// Runs `check` up to three times, until a run passes, and returns that
// run's result or the last. For the checks of a rate or a wait: a stall of
// the test machine (other tests, a busy build) only ever makes them late,
// so a run that meets the bound shows the code can; code that's wrong
// misses it every time. The bounds stay as tight as one run's.
inline testing::AssertionResult
inOneOfThreeTries(const std::function<testing::AssertionResult()> &check) {
  testing::AssertionResult result = check();
  for (int tries = 1; !result && tries < 3; ++tries)
    result = check();
  return result;
}

} // namespace ScratchPadd
