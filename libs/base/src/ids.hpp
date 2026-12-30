// New ids for traces and spans. For the library's own sources only.
#pragma once

#include <jumper/base/context.hpp>

#include <span>

namespace jumper::detail {

// Fills the id. It is rare and never all zero, and it is no secret: do not use it as one.
void make_id(std::span<unsigned char, 8> out) noexcept;
Trace new_trace() noexcept; // With new ids, and the flags 0.

} // namespace jumper::detail
