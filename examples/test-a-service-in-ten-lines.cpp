// Task: test a service over HTTP with one component replaced (TST-01). A test.
//
// A jumper::TestApplication is the application of main, from the same starters and modules. It listens on a free
// port, and `get` and `send` call it as a client outside does. The test needs no client starter and no address.
#include <jumper/async/async.hpp>
#include <jumper/jumper.hpp>
#include <jumper/test/test.hpp>
#include <jumper/web/web.hpp>

#include <algorithm>
#include <cstdio>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "shop/shop_fields.hpp"

struct NewOrder {
    std::string customer;
    std::vector<shop::Line> lines;
};
constexpr auto describe(jumper::type<NewOrder>) {
    using namespace jumper;
    return fields(field<&NewOrder::customer>(not_blank), field<&NewOrder::lines>(not_empty));
}

class OrderApi {
public:
    OrderApi(shop::Orders& orders, jumper::Logger& log) : orders_(orders), log_(log) {}
    std::optional<shop::Order> find(long long id) { return orders_.find(id); }
    jumper::Response place(NewOrder order) {
        const long long id = orders_.place(order.customer, std::move(order.lines));
        log_.info("placed order {order}", id);
        return jumper::Response{201}.with_header("location", "/orders/" + std::to_string(id));
    }

private:
    shop::Orders& orders_;
    jumper::Logger& log_;
};

// The modules of main.
void orders(jumper::Registry& app) {
    app.settings<shop::OrderSettings>("orders");
    app.add<shop::SystemClock>().as<shop::Clock>();
    app.add<shop::SqlStore>(jumper::deps<shop::Clock>{}).as<shop::Store>();
    app.add<shop::Orders>(jumper::deps<shop::Store, shop::OrderSettings>{});
}
void api(jumper::Registry& app) {
    app.add<OrderApi>(jumper::deps<shop::Orders, jumper::Logger>{});
    jumper::routes(app, [](jumper::Routes<OrderApi>& r) {
        r.route<"GET /orders/{id}">(&OrderApi::find);
        r.route<"POST /orders">(&OrderApi::place);
    });
}

jumper::Config settings() { return jumper::Config::of({{"orders.api-key", "test"}}); }

// TST-01, in seven lines: a free port, a fake in place of the store, and a call of the route.
bool an_order_is_found_over_http() {
    shop::MemoryStore fake; // before the application, so it lives longer
    fake.saved.push_back({7, "ann", {{"a-1", 2}}});
    jumper::TestApplication app{settings(), jumper::starters::async, jumper::starters::web, orders, api};
    app.replace<shop::Store>(fake);
    app.start();
    const jumper::Response answer = app.get("/orders/7");
    return answer.status() == 200 && jumper::from_json<shop::Order>(answer.body()).value().customer == "ann";
}

// A request with a body: `app.request` gives it the application's own address. The log line of the handler is there when `send` has returned.
bool a_placed_order_is_saved_and_logged() {
    shop::MemoryStore fake;
    jumper::TestApplication app{settings(), jumper::starters::async, jumper::starters::web, orders, api};
    app.replace<shop::Store>(fake);
    app.start();
    const jumper::Response answer = app.send(app.request("POST", "/orders").with_json(NewOrder{"ann", {{"a-1", 2}}}));
    const std::vector<jumper::LoggedLine> lines = app.log_lines();
    const auto placed = std::ranges::find(lines, "placed order {order}", &jumper::LoggedLine::message);
    return answer.status() == 201 && fake.saved.size() == 1 && placed != lines.end() && placed->logger == "OrderApi" && !placed->trace_id.empty();
}

// A failure: the test forgot the setting that the orders need. The start says which, before a port opens.
bool a_missing_setting_stops_the_start() {
    shop::MemoryStore fake;
    jumper::TestApplication app{jumper::Config::of({}), jumper::starters::async, jumper::starters::web, orders, api};
    app.replace<shop::Store>(fake);
    try {
        app.start();
        return false;
    } catch (const jumper::Error& error) {
        const jumper::Fault& fault = error.faults().front();
        const jumper::Fault::Detail* key = fault.detail("key");
        return fault.code == jumper::codes::missing_value && key && key->value == "orders.api-key";
    }
}

int main() {
    int failed = 0;
    if (!an_order_is_found_over_http()) ++failed, std::puts("an order is not found over HTTP");
    if (!a_placed_order_is_saved_and_logged()) ++failed, std::puts("a placed order is not saved and logged");
    if (!a_missing_setting_stops_the_start()) ++failed, std::puts("a missing setting does not stop the start");
    return failed;
}
