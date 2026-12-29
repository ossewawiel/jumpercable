// expect: jumper: a struct in jumper::Query has only fields that one text can fill
#include <jumper/web/web.hpp>

#include <cstddef>
#include <vector>

struct Page {
    std::vector<std::byte> cursor;
    int size = 20;
};
constexpr auto describe(jumper::type<Page>) { return jumper::fields(jumper::field<&Page::cursor>(), jumper::field<&Page::size>()); }

struct Order {
    long long id = 0;
};
constexpr auto describe(jumper::type<Order>) { return jumper::fields(jumper::field<&Order::id>()); }

class OrderApi {
public:
    std::vector<Order> list(jumper::Query<Page> page);
};

void api(jumper::Registry& app) {
    jumper::routes(app, [](jumper::Routes<OrderApi>& r) {
        r.route<"GET /orders">(&OrderApi::list); // wrong
    });
}
