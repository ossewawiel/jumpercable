// expect: jumper: a statement begins with sql(...)
#include <jumper/sql/sql.hpp>

void ping(jumper::SqlClient& db) {
    db.query("select 1"); // wrong
}
