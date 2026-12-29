// expect: jumper: a transaction handle comes with jumper-tx, after 0.1
#include <jumper/sql/sql.hpp>

void pay(jumper::SqlClient& db) {
    db.transaction([] {}); // wrong
}
