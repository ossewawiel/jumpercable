// Task: refuse a request, and know what the client gets (WEB-04, WEB-05, WEB-11, D-06). A failure.
//
// The library refuses a request whose values are wrong before the handler runs. One answer names every field:
//
//     POST /orders   {"customer":" ","lines":[{"sku":"","quantity":0}]}
//
//     400, content-type: application/problem+json
//     {"status":400,"title":"Bad Request","detail":"...","instance":"/orders","errors":[
//         {"field":"customer","rule":"not_blank"},
//         {"field":"lines[0].sku","rule":"not_empty"},
//         {"field":"lines[0].quantity","rule":"at_least(1)"}]}
//
// An entry holds the field and the rule, and never the value that was sent. `detail` is a sentence for people: a test
// reads `status` and `errors`. A body that is no JSON gives 400 without `errors`.
#include <jumper/async/async.hpp>
#include <jumper/jumper.hpp>
#include <jumper/web/web.hpp>

#include <stdexcept>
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
    OrderApi(shop::Orders& orders, const shop::OrderSettings& settings) : orders_(orders), most_lines_(settings.max_lines) {}

    // What the field list cannot say, the handler says: throw a problem. The client gets
    //     422 {"status":422,"title":"Unprocessable Content","detail":"an order has at most 100 lines","instance":"/orders",
    //          "errors":[{"field":"lines","rule":"at most 100"}]}
    // The library writes what stands here, so write nothing that the client may not see.
    jumper::Response place(NewOrder order) {
        if (order.lines.size() > static_cast<std::size_t>(most_lines_)) {
            throw jumper::Problem{422, "an order has at most " + std::to_string(most_lines_) + " lines"}.with_error("lines", "at most " + std::to_string(most_lines_));
        }
        const long long id = orders_.place(order.customer, std::move(order.lines));
        return jumper::Response{201}.with_header("location", "/orders/" + std::to_string(id));
    }

    // Where the caller is expected to send a wrong request, return the problem and throw nothing (D-06).
    //     GET /orders/8     410 {"status":410,"title":"Gone","detail":"order 8 was deleted","instance":"/orders/8"}
    jumper::Result<shop::Order, jumper::Problem> find(long long id) {
        if (id < first_kept_) return jumper::Problem{410, "order " + std::to_string(id) + " was deleted"};
        if (std::optional<shop::Order> order = orders_.find(id)) return *std::move(order);
        return jumper::Problem{404};
    }

    // Every other exception is a fault of the program. The client learns that, and nothing more (WEB-05):
    //     GET /orders/7/invoice     500 {"status":500,"title":"Internal Server Error","instance":"/orders/7/invoice"}
    // The text of the exception goes to the log, with the trace of the request, and never into the answer.
    jumper::Response invoice(long long id) {
        if (!orders_.find(id)) throw jumper::Problem{404};
        throw std::runtime_error("SELECT * FROM invoices WHERE order_id = " + std::to_string(id) + " failed: connection refused");
    }

private:
    shop::Orders& orders_;
    int most_lines_;
    long long first_kept_ = 5;
};

void orders(jumper::Registry& app) {
    app.settings<shop::OrderSettings>("orders");
    app.add<shop::SystemClock>().as<shop::Clock>();
    app.add<shop::SqlStore>(jumper::deps<shop::Clock>{}).as<shop::Store>();
    app.add<shop::Orders>(jumper::deps<shop::Store, shop::OrderSettings>{});
}

void api(jumper::Registry& app) {
    app.add<OrderApi>(jumper::deps<shop::Orders, shop::OrderSettings>{});
    jumper::routes(app, [](jumper::Routes<OrderApi>& r) {
        r.route<"POST /orders">(&OrderApi::place);
        r.route<"GET /orders/{id}">(&OrderApi::find);
        r.route<"GET /orders/{id}/invoice">(&OrderApi::invoice);
    });
}

int main(int argc, char** argv) { return jumper::run(argc, argv, jumper::starters::async, jumper::starters::web, orders, api); }
