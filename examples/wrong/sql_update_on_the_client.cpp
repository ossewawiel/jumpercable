// expect: jumper: a statement begins with sql(...)
#include <jumper/sql/sql.hpp>

void close(jumper::SqlClient& db, long long id) {
    db.update("update account set open = false where id = ?", id); // wrong
}
