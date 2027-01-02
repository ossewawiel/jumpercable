// A service with two routes that take a list and ask for no login: one plain handler and one awaiting handler. check.py sends
// it more than it can hold. Each handler keeps its list for half a second, as if it waited for a database.
#include <jumper/async/async.hpp>
#include <jumper/jumper.hpp>
#include <jumper/web/web.hpp>

#include <chrono>
#include <string>
#include <thread>
#include <vector>

namespace limits {

struct Row { // About 100 bytes, for the three bytes of `{},`.
    std::string sku, name, unit;
    int quantity = 1;
};
constexpr auto describe(jumper::type<Row>) { return jumper::fields(jumper::field<&Row::sku>(), jumper::field<&Row::name>(), jumper::field<&Row::unit>(), jumper::field<&Row::quantity>()); }
struct Import {
    std::vector<Row> rows;
};
constexpr auto describe(jumper::type<Import>) { return jumper::fields(jumper::field<&Import::rows>()); }

constexpr std::chrono::milliseconds work{500};

class Api {
public:
    void plain(Import import) {
        std::this_thread::sleep_for(work);
        static_cast<void>(import);
    }
    jumper::Task<> awaits(Import import) {
        co_await jumper::sleep_for(work);
        static_cast<void>(import);
    }
    // bench/measure.py asks this path until the service is up, and wants a list of ten items.
    jumper::Response fruits() { return jumper::Response{200}.with_body("[0,1,2,3,4,5,6,7,8,9]", "application/json"); }
};

void api(jumper::Registry& app) {
    app.add<Api>();
    jumper::routes(app, [](jumper::Routes<Api>& r) {
        r.route<"POST /plain">(&Api::plain);
        r.route<"POST /awaits">(&Api::awaits);
        r.route<"GET /fruits">(&Api::fruits);
    });
}

} // namespace limits

int main(int argc, char** argv) { return jumper::run(argc, argv, jumper::starters::async, jumper::starters::web, limits::api); }
