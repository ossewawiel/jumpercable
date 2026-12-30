#include "clock_state.hpp"

namespace jumper {

std::chrono::system_clock::time_point Clock::now() const noexcept { return std::chrono::system_clock::now(); }

} // namespace jumper
