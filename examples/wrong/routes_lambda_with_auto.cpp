// expect: jumper: the function that lists routes takes the routes of one component, with the type written out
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
    jumper::routes(app, [](auto& r) { r.template route<"GET /orders/{id}">(&OrderApi::find); }); // wrong
}
