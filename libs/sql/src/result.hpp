// What the database answered, and how its rows are read. For the library's own sources only.
#pragma once

#include <jumper/sql/driver.hpp>
#include <jumper/sql/sql.hpp>

#include <cstddef>
#include <vector>

namespace jumper::detail {

struct sql_result {
    SqlAnswer answer;
    // Which column each field of a struct reads. `sql_check_fields` finds it once, before the rows. One caller reads a
    // result, on one thread.
    mutable const shape* fields = nullptr;
    mutable std::vector<std::size_t> column_of;
};

} // namespace jumper::detail
