// expect: jumper: a handler cannot take this parameter
#include <jumper/web/web.hpp>

struct Order {
    long long id = 0;
};

class OrderApi {
public:
    void place(Order order);
};

void api(jumper::Registry& app) {
    jumper::routes(app, [](jumper::Routes<OrderApi>& r) {
        r.route<"POST /orders">(&OrderApi::place); // wrong
    });
}
