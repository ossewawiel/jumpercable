// Task: test a route over HTTP, with one component replaced (TST-01, TST-03, WEB-11). A test.
//
// The test builds the application from the modules of main, on a free port, and calls it as a client does. The client
// starter gives the client. Two such tests can run side by side: each application has a port of its own.
// This is the way without jumper-test. `test-a-service-in-ten-lines.cpp` is shorter: `jumper::TestApplication` takes
// the free port and brings the client.
#include <jumper/async/async.hpp>
#include <jumper/jumper.hpp>
#include <jumper/web/web.hpp>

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
    explicit OrderApi(shop::Orders& orders) : orders_(orders) {}
    std::optional<shop::Order> find(long long id) { return orders_.find(id); }
    jumper::Response place(NewOrder order) {
        const long long id = orders_.place(order.customer, std::move(order.lines));
        return jumper::Response{201}.with_header("location", "/orders/" + std::to_string(id));
    }

private:
    shop::Orders& orders_;
};

void orders(jumper::Registry& app) {
    app.settings<shop::OrderSettings>("orders");
    app.add<shop::SystemClock>().as<shop::Clock>();
    app.add<shop::SqlStore>(jumper::deps<shop::Clock>{}).as<shop::Store>();
    app.add<shop::Orders>(jumper::deps<shop::Store, shop::OrderSettings>{});
}

void api(jumper::Registry& app) {
    app.add<OrderApi>(jumper::deps<shop::Orders>{});
    jumper::routes(app, [](jumper::Routes<OrderApi>& r) {
        r.route<"GET /orders/{id}">(&OrderApi::find);
        r.route<"POST /orders">(&OrderApi::place);
    });
}

// The settings of every test here: a free port, and the key that the orders need.
jumper::Config settings() { return jumper::Config::of({{"server.port", "0"}, {"orders.api-key", "test"}}); }

// TST-01, in eight lines: a free port, a fake in place of the store, and a call of the route.
bool an_order_is_found_over_http() {
    shop::MemoryStore fake; // before the application, so it lives longer
    fake.saved.push_back({7, "ann", {{"a-1", 2}}});
    jumper::Application app{settings(), jumper::starters::async, jumper::starters::web, jumper::starters::http_client, orders, api};
    app.replace<shop::Store>(fake);
    app.start();
    const std::string url = app.component<jumper::HttpServer>().url(); // http://127.0.0.1:<the free port>
    const jumper::Response answer = app.component<jumper::HttpClient>().get(url + "/orders/7");
    return answer.status() == 200 && jumper::from_json<shop::Order>(answer.body()).value().customer == "ann";
}

// WEB-11: one answer names every field that failed, and the handler did not run.
bool a_wrong_order_names_every_field() {
    shop::MemoryStore fake;
    jumper::Application app{settings(), jumper::starters::async, jumper::starters::web, jumper::starters::http_client, orders, api};
    app.replace<shop::Store>(fake);
    app.start();
    const jumper::Request wrong = jumper::Request{"POST", app.component<jumper::HttpServer>().url() + "/orders"}.with_body(
        R"({"customer":" ","lines":[{"sku":"","quantity":0}]})", "application/json");
    const jumper::Response answer = app.component<jumper::HttpClient>().send(wrong);
    const jumper::Json problem = jumper::Json::parse(answer.body()).value();
    return answer.status() == 400 && answer.header("content-type") == "application/problem+json" && problem["errors"].size() == 3 &&
           problem["errors"][2]["field"].as_text() == "lines[0].quantity" && problem["errors"][2]["rule"].as_text() == "at_least(1)" && fake.saved.empty();
}

// WEB-06: a method that the path does not have.
bool a_wrong_method_names_the_right_ones() {
    shop::MemoryStore fake;
    jumper::Application app{settings(), jumper::starters::async, jumper::starters::web, jumper::starters::http_client, orders, api};
    app.replace<shop::Store>(fake);
    app.start();
    const jumper::Response answer = app.component<jumper::HttpClient>().send(jumper::Request{"PUT", app.component<jumper::HttpServer>().url() + "/orders/7"});
    return answer.status() == 405 && answer.header("allow") == "GET";
}

int main() {
    int failed = 0;
    if (!an_order_is_found_over_http()) ++failed, std::puts("an order is not found over HTTP");
    if (!a_wrong_order_names_every_field()) ++failed, std::puts("a wrong order does not name every field");
    if (!a_wrong_method_names_the_right_ones()) ++failed, std::puts("a wrong method does not name the right ones");
    return failed;
}
