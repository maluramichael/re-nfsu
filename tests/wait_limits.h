#pragma once
// Limits for tests that start the whole program and wait for lines of its log.
#include <chrono>

namespace nfsu::test {

// A busy machine makes the games slow, but not silent. So a wait has no tight limit of its own: it ends when a game
// writes nothing at all any more. kLongestWait is the backstop, also for -quit of the games.
constexpr std::chrono::seconds kQuietLimit{60};
constexpr std::chrono::seconds kLongestWait{600};

}  // namespace nfsu::test
