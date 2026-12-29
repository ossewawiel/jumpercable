// expect: jumper: a handler cannot return this type
#include <jumper/web/web.hpp>

#include <string>

class OrderApi {
public:
    jumper::Result<std::string, jumper::Problem> name(long long id);
};

void api(jumper::Registry& app) {
    jumper::routes(app, [](jumper::Routes<OrderApi>& r) {
        r.route<"GET /orders/{id}/name">(&OrderApi::name); // wrong
    });
}
