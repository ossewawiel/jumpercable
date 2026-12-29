#include <jumper/base/version.hpp>

#include <expected>

// The library's own sources may use C++23. This line fails on a compiler that is set to an older standard.
static_assert(__cpp_lib_expected >= 202202L, "Jumpercable's own sources need the C++23 library");

namespace jumper {

std::string_view version() noexcept { return "0.0.1"; }

} // namespace jumper
