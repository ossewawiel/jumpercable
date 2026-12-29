// expect: jumper: a handler cannot return this type
#include <jumper/web/web.hpp>

struct Order {
    long long id = 0;
};
constexpr auto describe(jumper::type<Order>) { return jumper::fields(jumper::field<&Order::id>()); }

class OrderApi {
public:
    int count();
};

void api(jumper::Registry& app) {
    jumper::routes(app, [](jumper::Routes<OrderApi>& r) {
        r.route<"GET /orders/count">(&OrderApi::count); // wrong
    });
}
