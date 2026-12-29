// expect: jumper: a request has one body, and this handler takes two
#include <jumper/web/web.hpp>

struct Order {
    long long id = 0;
};
constexpr auto describe(jumper::type<Order>) { return jumper::fields(jumper::field<&Order::id>()); }

class OrderApi {
public:
    void merge(Order first, Order second);
};

void api(jumper::Registry& app) {
    jumper::routes(app, [](jumper::Routes<OrderApi>& r) {
        r.route<"POST /orders/merged">(&OrderApi::merge); // wrong
    });
}
