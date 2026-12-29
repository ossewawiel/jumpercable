// expect: jumper: two parameters in braces of this route have one name
#include <jumper/web/web.hpp>

#include <string>
#include <vector>

struct Order {
    long long id = 0;
    std::string customer;
};
constexpr auto describe(jumper::type<Order>) {
    using namespace jumper;
    return fields(field<&Order::id>(), field<&Order::customer>());
}

class OrderApi {
public:
    Order line(long long order, long long line);
};

void api(jumper::Registry& app) {
    jumper::routes(app, [](jumper::Routes<OrderApi>& r) {
        r.route<"GET /orders/{id}/lines/{id}">(&OrderApi::line); // wrong
    });
}
