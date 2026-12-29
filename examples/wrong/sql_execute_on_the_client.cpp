// expect: jumper: a statement begins with sql(...)
#include <jumper/sql/sql.hpp>

void clean(jumper::SqlClient& db) {
    db.execute("delete from session"); // wrong
}
