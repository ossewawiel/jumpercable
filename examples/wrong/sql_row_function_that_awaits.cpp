// expect: jumper: the function of query(function) is a plain function that returns one value for each row
#include <jumper/sql/sql.hpp>

#include <string>

jumper::Task<std::string> name_of(const jumper::SqlRow& row);

void names(jumper::AwaitingSqlClient& db) {
    db.sql("select name from site").query(name_of); // wrong
}
