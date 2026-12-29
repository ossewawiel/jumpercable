// expect: jumper: this connection goes back before its statement runs
#include <jumper/sql/sql.hpp>

void ping(jumper::SqlClient& db) {
    db.connection().sql("select 1").update(); // wrong
}
