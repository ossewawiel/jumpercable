// expect: jumper: a value for a statement is a bool, a whole number, a double, a text
#include <jumper/sql/sql.hpp>

#include <string>

struct Owner {
    long long id = 0;
    std::string last_name;
};

void add(jumper::SqlClient& db, const Owner& owner) {
    db.sql("insert into owners (id, last_name) values (:owner)").param("owner", owner).update(); // wrong
}
