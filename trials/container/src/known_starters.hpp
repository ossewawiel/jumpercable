// Which starter supplies which type. The library's build would write this table from the starters' own lists. The trial has one row.
#pragma once
#include <string_view>

namespace jumper {
inline std::string_view starter_for(std::string_view type) {
    struct Row { std::string_view type, starter; };
    static constexpr Row rows[] = {{"Mailer", "starters::mail"}};
    for (const Row& row : rows)
        if (row.type == type) return row.starter;
    return {};
}
}  // namespace jumper
