// What stands in the text of a statement, and what the database gets of it. For the library's own sources only.
#pragma once

#include <jumper/sql/driver.hpp>
#include <jumper/sql/sql.hpp>

#include <string>
#include <string_view>
#include <vector>

namespace jumper::detail {

// One piece of a text: SQL that goes on as it is, a name, or the marker that belongs to the database.
struct sql_piece {
    enum class kind : unsigned char { text, name, marker };
    kind is;
    std::string_view text; // Of a name: without its colon.
};
// Nothing inside quotes or a comment is a name or a marker. What is never closed goes on to the end of the text.
std::vector<sql_piece> sql_pieces(const SqlDialect& dialect, std::string_view text);

// The first word, in small letters. White space, comments and a `;` before it do not count.
std::string sql_first_word(const SqlDialect& dialect, std::string_view text);

struct sql_sent {
    std::string text;
    std::vector<SqlValue> values;
};
// The text with the markers of the database, and its values in their order. Throws JUMPER-SQL-0001.
sql_sent sql_compose(const SqlDialect& dialect, const sql_call& call);

SqlFailure sql_failure(SqlFailure::Kind kind, bool answered, std::string said, std::string stage = {});
Error sql_fault(Code code, const std::string& reason, std::vector<Fault::Detail> details, std::string fix = {});

} // namespace jumper::detail
