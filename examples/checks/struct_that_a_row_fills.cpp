// Which structs `query<T>()` takes (D-69). A struct with a field that no column fills does not compile there, and the files
// `sql_row_with_*.cpp` in examples/wrong show that. This file holds what must go on compiling beside it: every kind of field
// that a column fills, a field that is skipped, and the two other ways to use a struct that no row fills.
#include <jumper/sql/sql.hpp>

#include <chrono>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace {

struct Every {
    bool open = false;
    int count = 0;
    std::optional<long long> parent;
    double weight = 0;
    std::optional<std::string> note;
    std::chrono::sys_time<std::chrono::microseconds> created_at;
    std::optional<std::chrono::system_clock::time_point> closed_at;
    std::vector<std::byte> seal;
    std::optional<std::vector<std::byte>> picture;
    std::vector<std::string> remarks; // Skipped, so no column is asked for it.
};
constexpr auto describe(jumper::type<Every>) {
    using namespace jumper;
    return fields(field<&Every::open>(), field<&Every::count>(), field<&Every::parent>(), field<&Every::weight>(), field<&Every::note>(),
                  field<&Every::created_at>(), field<&Every::closed_at>(), field<&Every::seal>(), field<&Every::picture>(), skip<&Every::remarks>());
}

struct Order {
    long long id = 0;
    std::chrono::seconds took{0};
    std::vector<std::string> lines;
};
constexpr auto describe(jumper::type<Order>) {
    using namespace jumper;
    return fields(field<&Order::id>(), field<&Order::took>(), field<&Order::lines>());
}

} // namespace

std::size_t rows(jumper::SqlClient& db) { return db.sql("select * from every").query<Every>().list().size(); }
jumper::Task<std::size_t> rows_later(jumper::AwaitingSqlClient& db) {
    const std::vector<Every> found = co_await db.sql("select * from every").query<Every>().list();
    co_return found.size();
}

// Only the fields that the statement names are read, so a struct with a list still gives its values.
std::size_t add(jumper::SqlClient& db, long long id) {
    Order order;
    order.id = id;
    return static_cast<std::size_t>(db.sql("insert into orders (id) values (:id)").param_source(order).update());
}
// A function makes what no column fills.
long long seconds_of(jumper::SqlClient& db, long long id) {
    const Order order = db.sql("select id, seconds from orders where id = :id")
                            .param("id", id)
                            .query([](const jumper::SqlRow& row) { return Order{row.get<long long>("id"), std::chrono::seconds{row.get<long long>("seconds")}, {}}; })
                            .single();
    return order.took.count();
}
