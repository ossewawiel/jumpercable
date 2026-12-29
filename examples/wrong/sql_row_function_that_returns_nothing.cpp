// expect: jumper: the function of query(function) is a plain function that returns one value for each row
#include <jumper/sql/sql.hpp>

#include <vector>

void ids(jumper::SqlClient& db, std::vector<long long>& all) {
    db.sql("select id from owners").query([&all](const jumper::SqlRow& row) { all.push_back(row.get<long long>("id")); }); // wrong
}
