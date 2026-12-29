// expect: jumper: a value has a name
#include <jumper/sql/sql.hpp>

long long count(jumper::SqlClient& db, long long owner) {
    return db.sql("select count(*) from pets where owner_id = ?").param(owner).query<long long>().single(); // wrong
}
