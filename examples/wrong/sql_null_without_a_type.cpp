// expect: jumper: a null needs a type
#include <jumper/sql/sql.hpp>

#include <optional>

void forget(jumper::SqlClient& db, long long id) {
    db.sql("update orders set paid_by = :method where id = :id").param("method", std::nullopt).param("id", id).update(); // wrong
}
