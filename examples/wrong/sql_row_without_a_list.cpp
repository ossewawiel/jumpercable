// expect: jumper: query<T>() reads a struct with a field list, or one value
#include <jumper/sql/sql.hpp>

#include <string>
#include <vector>

struct Owner {
    long long id = 0;
    std::string last_name;
};

std::vector<Owner> all(jumper::SqlClient& db) {
    return db.sql("select id, last_name from owners").query<Owner>().list(); // wrong
}
