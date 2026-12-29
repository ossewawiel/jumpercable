// Task: trace and measure work of your own (OPS-02, OPS-04, CTX-05).
//
// The starter `telemetry` needs no code for the usual things: every request has a span and a point in
// `http.server.request.duration`, every call of another service has a span and carries the trace on, and every log
// line has the trace in it. This file shows what is left for the program: a span, a counter and a duration of its own.
//
// Where the data goes is a setting, with OpenTelemetry's own names:
//
//     OTEL_SERVICE_NAME=shop
//     OTEL_EXPORTER_OTLP_ENDPOINT=http://localhost:4318        # the default: a collector beside the program
#include <jumper/async/async.hpp>
#include <jumper/jumper.hpp>
#include <jumper/telemetry/telemetry.hpp>
#include <jumper/web/web.hpp>

#include <chrono>
#include <string>
#include <utility>
#include <vector>

#include "shop/shop_fields.hpp"

inline constexpr jumper::Code out_of_stock{"SHOP-STK-0001"};

struct Basket {
    std::string customer;
    std::string channel = "web"; // one of a few fixed words: it may be an attribute of a counter
    std::vector<shop::Line> lines;
};
constexpr auto describe(jumper::type<Basket>) {
    using namespace jumper;
    return fields(field<&Basket::customer>(not_blank), field<&Basket::channel>(), field<&Basket::lines>(not_empty));
}

class Stock {
public:
    jumper::Task<bool> reserve(std::vector<shop::Line> lines); // asks the warehouse, with the awaiting client
};

class Checkout {
public:
    Checkout(shop::Orders& orders, Stock& stock, jumper::Telemetry& telemetry, jumper::Logger& log)
        : orders_(orders), stock_(stock), telemetry_(telemetry), log_(log), placed_(telemetry.counter("shop.orders.placed", "{order}")),
          pricing_(telemetry.histogram("shop.pricing.duration", "s")) {}

    // The handler of `POST /checkout`. The starter has made the span of the request already: `POST /checkout`.
    jumper::Task<jumper::Response> place(Basket basket) {
        // A span around a task. It ends when the task has ended. The call of the warehouse inside it is its child.
        const bool reserved = co_await telemetry_.span("reserve stock", stock_.reserve(basket.lines));
        if (!reserved) {
            jumper::Span::current().fail("out_of_stock"); // the span of the request is an error now, and says of which kind
            throw jumper::Problem{409, jumper::Error{out_of_stock, "a line of the basket is not in stock"}};
        }

        // A span around plain code. It returns what the code returns.
        const auto began = std::chrono::steady_clock::now();
        const long long cents = telemetry_.span("price order", [&] { return price(basket); });
        pricing_.record(std::chrono::steady_clock::now() - began);

        const long long id = orders_.place(basket.customer, std::move(basket.lines));
        placed_.add(1, {{"shop.channel", basket.channel}});
        log_.info("placed order {order} for {cents} cents", id, cents); // the line has the trace_id and the span_id of the request
        co_return jumper::Response{201}.with_header("location", "/orders/" + std::to_string(id));
    }

private:
    long long price(const Basket& basket) {
        jumper::Span::current().set("shop.lines", basket.lines.size()); // a fact of the span "price order"
        long long cents = 0;
        for (const shop::Line& line : basket.lines) cents += 250 * line.quantity;
        return cents;
    }

    shop::Orders& orders_;
    Stock& stock_;
    jumper::Telemetry& telemetry_;
    jumper::Logger& log_;
    jumper::Counter& placed_;
    jumper::Histogram& pricing_;
};

void checkout(jumper::Registry& app) {
    app.settings<shop::OrderSettings>("orders");
    app.add<shop::MemoryStore>().as<shop::Store>();
    app.add<shop::Orders>(jumper::deps<shop::Store, shop::OrderSettings>{});
    app.add<Stock>();
    app.add<Checkout>(jumper::deps<shop::Orders, Stock, jumper::Telemetry, jumper::Logger>{});
    jumper::routes(app, [](jumper::Routes<Checkout>& r) { r.route<"POST /checkout">(&Checkout::place); });
}

int main(int argc, char** argv) {
    return jumper::run(argc, argv, jumper::starters::async, jumper::starters::web, jumper::starters::http_client, jumper::starters::telemetry, checkout);
}
