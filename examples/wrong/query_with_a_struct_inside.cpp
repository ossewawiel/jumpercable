// expect: jumper: a struct in jumper::Query has only fields that one text can fill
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
struct Range {
    int from = 0;
    int to = 0;
};
constexpr auto describe(jumper::type<Range>) {
    using namespace jumper;
    return fields(field<&Range::from>(), field<&Range::to>());
}
struct Search {
    std::string customer;
    Range range;
};
constexpr auto describe(jumper::type<Search>) {
    using namespace jumper;
    return fields(field<&Search::customer>(), field<&Search::range>());
}

class OrderApi {
public:
    std::vector<Order> search(jumper::Query<Search> search);
};

void api(jumper::Registry& app) {
    jumper::routes(app, [](jumper::Routes<OrderApi>& r) {
        r.route<"GET /orders">(&OrderApi::search); // wrong
    });
}
