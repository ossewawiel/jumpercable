// Task: serve routes (WEB-01 to WEB-06, D-30). The common case.
//
// A handler is a member function of a component, in plain code. It takes typed values and returns a value. The library
// reads the path, the query and the body before the handler runs, and writes the answer after it.
//
//     GET  /orders/7                    200 {"id":7,"customer":"ann","lines":[{"sku":"a-1","quantity":2}]}
//     GET  /orders/8                    404, as application/problem+json
//     GET  /orders/seven                400: the part `seven` is no whole number
//     POST /orders   {"customer":"ann","lines":[{"sku":"a-1","quantity":2}]}      201, with `location: /orders/9`
//     GET  /orders?customer=ann&pageSize=50                                       200 [ ... ]
//     PUT  /orders/7                    405, with `allow: GET`
#include <jumper/async/async.hpp>
#include <jumper/jumper.hpp>
#include <jumper/web/web.hpp>

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "shop/shop_fields.hpp"

// The body of POST /orders.
struct NewOrder {
    std::string customer;
    std::vector<shop::Line> lines;
};
constexpr auto describe(jumper::type<NewOrder>) {
    using namespace jumper;
    return fields(field<&NewOrder::customer>(not_blank), field<&NewOrder::lines>(not_empty));
}

// The query of GET /orders. Both parameters may be absent.
struct Search {
    std::optional<std::string> customer;
    int page_size = 20;
};
constexpr auto describe(jumper::type<Search>) {
    using namespace jumper;
    return fields(field<&Search::customer>(), field<&Search::page_size>(at_least(1), at_most(200)));
}

class OrderApi {
public:
    explicit OrderApi(shop::Orders& orders) : orders_(orders) {}

    // The number in the path arrives as a number. An empty optional is the answer 404.
    std::optional<shop::Order> find(long long id) { return orders_.find(id); }

    // The body arrives as a struct, read and checked against the rules of its field list.
    jumper::Response place(NewOrder order) {
        const long long id = orders_.place(order.customer, std::move(order.lines));
        return jumper::Response{201}.with_header("location", "/orders/" + std::to_string(id));
    }

    std::vector<shop::Order> search(jumper::Query<Search> search);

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
        r.route<"GET /orders">(&OrderApi::search);
    });
}

// The web starter brings the server. It listens on `server.port`, 8080, when every component has started.
int main(int argc, char** argv) { return jumper::run(argc, argv, jumper::starters::async, jumper::starters::web, orders, api); }
