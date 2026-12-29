// expect: jumper: a handler cannot take this parameter
#include <jumper/web/web.hpp>

struct Order {
    long long id = 0;
};
constexpr auto describe(jumper::type<Order>) { return jumper::fields(jumper::field<&Order::id>()); }

#include <string_view>

class OrderApi {
public:
    Order find(std::string_view id);
};

void api(jumper::Registry& app) {
    jumper::routes(app, [](jumper::Routes<OrderApi>& r) {
        r.route<"GET /orders/{id}">(&OrderApi::find); // wrong
    });
}
