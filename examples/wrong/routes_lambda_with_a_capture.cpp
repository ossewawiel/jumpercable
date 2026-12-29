// expect: jumper: the function that lists routes is a lambda that captures nothing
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
    static const bool with_find = true;
    jumper::routes(app, [&](jumper::Routes<OrderApi>& r) { // wrong
        if (with_find) r.route<"GET /orders/{id}">(&OrderApi::find);
    });
}
