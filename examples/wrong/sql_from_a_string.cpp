// expect: jumper: SQL is text in quotes, and a value never becomes a part of it
#include <jumper/sql/sql.hpp>

#include <string>

long long count(jumper::SqlClient& db, const std::string& name) {
    return db.sql("select count(*) from owners where last_name = '" + name + "'").query<long long>().single(); // wrong
}
