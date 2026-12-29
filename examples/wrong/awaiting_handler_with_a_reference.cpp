// expect: jumper: an awaiting function takes its parameters by value
#include <jumper/web/web.hpp>

struct Order {
    long long id = 0;
};
constexpr auto describe(jumper::type<Order>) { return jumper::fields(jumper::field<&Order::id>()); }

class OrderApi {
public:
    jumper::Task<Order> find(const std::string& id) { co_return Order{static_cast<long long>(id.size())}; } // wrong
};

void api(jumper::Registry& app) {
    jumper::routes(app, [](jumper::Routes<OrderApi>& r) { r.route<"GET /orders/{id}">(&OrderApi::find); });
}
