// expect: jumper: SQL is text in quotes, and a value never becomes a part of it
#include <jumper/sql/sql.hpp>

#include <string>

jumper::Sql by_column(const std::string& column) {
    return jumper::Sql{"select id from owners order by "} + column; // wrong
}
