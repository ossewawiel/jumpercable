// expect: jumper: a value for a statement is a bool, a whole number, a double, a text
#include <jumper/sql/sql.hpp>

#include <chrono>

void mark(jumper::SqlClient& db, std::chrono::sys_time<std::chrono::duration<double>> at) {
    db.sql("update job set started_at = :at").param("at", at).update(); // wrong
}
