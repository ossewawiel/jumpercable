// expect: jumper: a route is written in the angle brackets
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
        r.get("/orders/{id}", &OrderApi::find); // wrong
    });
}
