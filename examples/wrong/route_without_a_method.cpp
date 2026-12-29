// expect: jumper: a route is a method in capitals, one space and a path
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
        r.route<"/orders/{id}">(&OrderApi::find); // wrong
    });
}
