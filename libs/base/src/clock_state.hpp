// What stands behind jumper::Clock. For the library's own sources only.
#pragma once

#include <jumper/base/clock.hpp>

namespace jumper::detail {

// The real clock has no state. A test clock is not in the thin slice: `jumper::TestClock` is declared and has no body, so
// a program that uses it does not link.
struct clock_state {};

} // namespace jumper::detail
