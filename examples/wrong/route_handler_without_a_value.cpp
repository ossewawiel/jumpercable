// expect: jumper: the handler takes no value for the 2nd parameter in braces of its route
#include <jumper/web/web.hpp>

struct Order {
    long long id = 0;
};
constexpr auto describe(jumper::type<Order>) { return jumper::fields(jumper::field<&Order::id>()); }

class OrderApi {
public:
    Order find(long long id);
};

void api(jumper::Registry& app) {
    jumper::routes(app, [](jumper::Routes<OrderApi>& r) {
        r.route<"GET /orders/{id}/lines/{line}">(&OrderApi::find); // wrong
    });
}
