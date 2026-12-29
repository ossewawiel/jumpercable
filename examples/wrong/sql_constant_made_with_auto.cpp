// expect: jumper: this is a pointer to a text, and jumper::Sql takes only the text in quotes itself
#include <jumper/sql/sql.hpp>

inline constexpr auto open_orders = "select count(*) from orders where paid_by is null";

long long count(jumper::SqlClient& db) {
    return db.sql(open_orders).query<long long>().single(); // wrong
}
