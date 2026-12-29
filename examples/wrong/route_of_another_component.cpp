// expect: jumper: a handler is a member function of the component of these routes
#include <jumper/web/web.hpp>

struct Order {
    long long id = 0;
};
constexpr auto describe(jumper::type<Order>) { return jumper::fields(jumper::field<&Order::id>()); }

class Orders {
public:
    Order find(long long id);
};
class OrderApi {};

void api(jumper::Registry& app) {
    jumper::routes(app, [](jumper::Routes<OrderApi>& r) {
        r.route<"GET /orders/{id}">(&Orders::find); // wrong
    });
}
