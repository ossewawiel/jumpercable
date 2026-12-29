// expect: jumper: sql(...) runs nothing yet
#include <jumper/sql/sql.hpp>

void remove(jumper::SqlClient& db, long long id) {
    db.sql("delete from owners where id = :id").param("id", id); // wrong
}
