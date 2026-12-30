// expect: jumper: a field of this struct is a std::vector, a duration or another struct, and no column of a row fills one
#include <jumper/sql/sql.hpp>

#include <string>
#include <vector>

struct Order {
    long long id = 0;
    std::vector<std::string> lines;
};
constexpr auto describe(jumper::type<Order>) {
    using namespace jumper;
    return fields(field<&Order::id>(), field<&Order::lines>());
}

std::vector<Order> all(jumper::SqlClient& db) {
    return db.sql("select id, lines from orders").query<Order>().list(); // wrong
}
