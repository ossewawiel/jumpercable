// expect: jumper: a GET request has no body, and this handler takes one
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
struct Filter {
    std::string customer;
};
constexpr auto describe(jumper::type<Filter>) {
    using namespace jumper;
    return fields(field<&Filter::customer>());
}

class OrderApi {
public:
    std::vector<Order> search(Filter filter);
};

void api(jumper::Registry& app) {
    jumper::routes(app, [](jumper::Routes<OrderApi>& r) {
        r.route<"GET /orders">(&OrderApi::search); // wrong
    });
}
