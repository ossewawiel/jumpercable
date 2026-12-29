// expect: jumper: an awaiting handler takes every value by value
#include <jumper/web/web.hpp>

struct Order {
    long long id = 0;
};
constexpr auto describe(jumper::type<Order>) { return jumper::fields(jumper::field<&Order::id>()); }

class OrderApi {
public:
    jumper::Task<Order> change(Order& order); // jumper-async lets this pass, because a component arrives as a reference
};

void api(jumper::Registry& app) {
    jumper::routes(app, [](jumper::Routes<OrderApi>& r) {
        r.route<"PUT /orders">(&OrderApi::change); // wrong
    });
}
