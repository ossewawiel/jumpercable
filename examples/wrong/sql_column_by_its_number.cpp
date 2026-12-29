// expect: jumper: a column is read by its name
#include <jumper/sql/sql.hpp>

#include <vector>

std::vector<long long> ids(jumper::SqlClient& db) {
    return db.sql("select id from owners").query([](const jumper::SqlRow& row) { return row.get<long long>(0); }).list(); // wrong
}
