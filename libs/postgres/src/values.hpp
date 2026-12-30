// Values on their way to PostgreSQL and back, as text. For the library's own sources only.
#pragma once

#include <jumper/sql/driver.hpp>
#include <jumper/sql/sql.hpp>

#include <optional>
#include <string>
#include <string_view>

namespace jumper::detail {

using postgres_type = unsigned int; // The number that PostgreSQL gives a type.

// The type that is sent with a value. Nothing: this driver does not send such a value.
std::optional<postgres_type> postgres_type_of(const SqlValue& value) noexcept;
std::string postgres_text_of(const SqlValue& value);

SqlColumn postgres_column(std::string name, postgres_type type);
// False: the server sent something that is no value of this type.
bool read_postgres_value(const SqlColumn& column, std::string_view text, SqlValue& value);

SqlFailure::Kind postgres_failure_kind(std::string_view sqlstate) noexcept;

} // namespace jumper::detail
