#pragma once

#include <string_view>

namespace jumper {

/// The version of the linked library, for example "0.0.1".
[[nodiscard]] std::string_view version() noexcept;

} // namespace jumper
