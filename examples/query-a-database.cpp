// Task: query a database with plain SQL (DATA-01, DATA-02, D-08, D-30). The common case.
//
// The SQL is text in quotes, and each value goes beside it under a name. A row comes back as a struct with a field
// list. The class asks for jumper::SqlClient in plain code, and for jumper::AwaitingSqlClient in awaiting code: both
// use the same pool. The migration of this schema is a file, `db/migration/V1__orders.sql`, which the starter `migrate`
// applies before the first start function of the application runs.
#include <jumper/async/async.hpp>
#include <jumper/jumper.hpp>
#include <jumper/migrate/migrate.hpp>
#include <jumper/postgres/postgres.hpp>
#include <jumper/sql/sql.hpp>

#include <optional>
#include <string>
#include <vector>

#include "shop/shop_fields.hpp"

// One row of the table `orders`. The columns are `id`, `customer` and `paid_by`: the names of the fields.
struct OrderRow {
    long long id = 0;
    std::string customer;
    std::optional<std::string> paid_by; // A column that can be null is a std::optional.
};
constexpr auto describe(jumper::type<OrderRow>) {
    using namespace jumper;
    return fields(field<&OrderRow::id>(), field<&OrderRow::customer>(), field<&OrderRow::paid_by>());
}

// Plain code: the default. Each call waits on its own thread while the engine does the work.
class OrderTable {
public:
    explicit OrderTable(jumper::SqlClient& db) : db_(db) {}

    // No row is an answer here, so the caller gets an empty optional. `single()` would throw for no row.
    std::optional<OrderRow> find(long long id) {
        return db_.sql("select id, customer, paid_by from orders where id = :id").param("id", id).query<OrderRow>().optional();
    }

    // A filter that is not always there. The part is text in quotes too, so no value can reach the SQL through it.
    // The value is given in every case: the value of a part that is off is not sent.
    std::vector<OrderRow> open_orders(const std::optional<std::string>& customer) {
        return db_.sql(jumper::Sql{"select id, customer, paid_by from orders where paid_by is null"} +
                       jumper::Sql::when(customer.has_value(), " and customer = :customer") + " order by id")
            .param("customer", customer)
            .query<OrderRow>()
            .list();
    }

    // The values of a struct, by the names of its fields. The database makes the id, and gives it back as one value.
    long long add(const OrderRow& order) {
        return db_.sql("insert into orders (customer, paid_by) values (:customer, :paid_by) returning id").param_source(order).query<long long>().single();
    }

    // How many rows changed.
    bool pay(long long id, const std::string& method) {
        return db_.sql("update orders set paid_by = :method where id = :id and paid_by is null").param("method", method).param("id", id).update() == 1;
    }

    // Several ids at once: a list becomes `in (?, ?, ?)`.
    std::vector<shop::Line> lines_of(const std::vector<long long>& orders) {
        if (orders.empty()) return {};
        return db_.sql("select sku, quantity from order_line where order_id in (:orders) order by sku").param("orders", orders).query<shop::Line>().list();
    }

    // Several statements that count as one piece of work: they go over one connection, between `begin` and `commit`.
    // When this function ends without the commit, the pool undoes the work before anybody else gets the connection.
    // One statement is made once and runs for each line: the next `param_source` takes the place of the last.
    void add_with_lines(const OrderRow& order, const std::vector<shop::Line>& lines) {
        jumper::SqlConnection one = db_.connection();
        one.sql("begin").update();
        const long long id = one.sql("insert into orders (customer) values (:customer) returning id").param_source(order).query<long long>().single();
        jumper::SqlStatement add_line = one.sql("insert into order_line (order_id, sku, quantity) values (:order_id, :sku, :quantity)");
        add_line.param("order_id", id);
        for (const shop::Line& line : lines) add_line.param_source(line).update();
        one.sql("commit").update();
    }

private:
    jumper::SqlClient& db_;
};

// Awaiting code: the same calls, and each gives a task. The event loop serves other requests meanwhile.
class OrderReports {
public:
    explicit OrderReports(jumper::AwaitingSqlClient& db) : db_(db) {}

    jumper::Task<long long> unpaid() { co_return co_await db_.sql("select count(*) from orders where paid_by is null").query<long long>().single(); }

    // A row that no struct fits, such as one column of a sum or of a `max`, is read by name in a function of your own.
    jumper::Task<std::optional<std::chrono::system_clock::time_point>> last_order(std::string customer) {
        co_return co_await db_.sql("select max(placed_at) as last from orders where customer = :customer")
            .param("customer", customer)
            .query([](const jumper::SqlRow& row) { return row.get<std::optional<std::chrono::system_clock::time_point>>("last"); })
            .single();
    }

private:
    jumper::AwaitingSqlClient& db_;
};

void orders(jumper::Registry& app) {
    app.add<OrderTable>(jumper::deps<jumper::SqlClient>{});
    app.add<OrderReports>(jumper::deps<jumper::AwaitingSqlClient>{});
}

// The settings, in `application.yaml` or as `--key=value`:
//     jumper.datasource.url: postgresql://localhost:5432/shop
//     jumper.datasource.username: shop
//     jumper.datasource.hikari.maximum-pool-size: 10        # the default
//     jumper.flyway.locations: db/migration                 # the default
// The password stands in no file: the environment gives it, as `JUMPER_DATASOURCE_PASSWORD`.
// "shop --jumper-check" reports a wrong address, a migration with a wrong name and two files of one version, and it
// opens no connection for that (CLI-02).
int main(int argc, char** argv) {
    return jumper::run(argc, argv, jumper::starters::async, jumper::starters::sql, jumper::starters::postgres, jumper::starters::migrate, orders);
}
