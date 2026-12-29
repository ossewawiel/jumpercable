// expect: jumper: query<T>() reads a row by the field list of T, and takes no function
#include <jumper/sql/sql.hpp>

#include <vector>

struct Owner {
    long long id = 0;
};

std::vector<Owner> all(jumper::SqlClient& db) {
    db.sql("select id from owners").query<Owner>([](const jumper::SqlRow& row) { return Owner{row.get<long long>("id")}; }); // wrong
    return {};
}
