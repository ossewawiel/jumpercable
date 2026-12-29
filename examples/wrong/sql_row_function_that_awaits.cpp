// expect: jumper: the function of query(function) is a plain function that makes one value from one row
#include <jumper/sql/sql.hpp>

#include <string>
#include <vector>

jumper::Task<std::string> name_of(jumper::SqlRow row);

jumper::Task<int> names(jumper::AwaitingSqlClient& db) {
    auto all = db.sql("select name from site").query(name_of); // wrong
    co_return 0;
}
