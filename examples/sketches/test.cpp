// Sketches for jumper-test (AG-01). Each one is a use that the header must carry. They are short on purpose: the files
// one level up are the examples to start from.
#include <jumper/async/async.hpp>
#include <jumper/jumper.hpp>
#include <jumper/telemetry/telemetry.hpp>
#include <jumper/test/test.hpp>
#include <jumper/web/web.hpp>

#include <algorithm>
#include <chrono>
#include <string>
#include <vector>

#include "clinic.hpp"

namespace clinic {
constexpr auto describe(jumper::type<Owner>) {
    using namespace jumper;
    return fields(field<&Owner::id>(), field<&Owner::first_name>(), field<&Owner::last_name>(not_blank), field<&Owner::telephone>());
}
class OwnerApi {
public:
    explicit OwnerApi(Owners& owners) : owners_(owners) {}
    std::optional<Owner> find(int id) { return owners_.find(id); }
    jumper::Response add(Owner) { return jumper::Response{201}; }

private:
    Owners& owners_;
};
} // namespace clinic

void owners(jumper::Registry& app) { app.add<clinic::MemoryOwners>().as<clinic::Owners>(); }
void owner_api(jumper::Registry& app) {
    app.add<clinic::OwnerApi>(jumper::deps<clinic::Owners>{});
    jumper::routes(app, [](jumper::Routes<clinic::OwnerApi>& r) {
        r.route<"GET /owners/{id}">(&clinic::OwnerApi::find);
        r.route<"POST /owners">(&clinic::OwnerApi::add);
    });
}

// 1. The whole application, and one call.
namespace test_sketch1 {
bool test() {
    jumper::TestApplication app{jumper::Config::of({}), jumper::starters::async, jumper::starters::web, owners, owner_api};
    app.start();
    return app.get("/owners/1").status() == 404;
}
} // namespace test_sketch1

// 2. A request with a body and a header.
namespace test_sketch2 {
bool test() {
    jumper::TestApplication app{jumper::Config::of({}), jumper::starters::async, jumper::starters::web, owners, owner_api};
    app.start();
    const jumper::Response answer = app.send(jumper::Request{"POST", "/owners"}.with_json(clinic::Owner{0, "Ann", "Lee", "555"}).with_header("x-request-id", "t-1"));
    return answer.status() == 201;
}
} // namespace test_sketch2

// 3. One component replaced, and a slice that is given what it needs.
namespace test_sketch3 {
bool test() {
    clinic::MemoryOwners fake;
    jumper::TestApplication whole{jumper::Config::of({}), jumper::starters::async, jumper::starters::web, owners, owner_api};
    whole.replace<clinic::Owners>(fake);
    whole.start();
    jumper::TestApplication slice{jumper::Config::of({}), jumper::starters::async, jumper::starters::web, owner_api};
    slice.provide<clinic::Owners>(fake);
    slice.start();
    return whole.get("/owners/1").status() == 404 && slice.get("/owners/1").status() == 404 && slice.url() != whole.url();
}
} // namespace test_sketch3

// 4. The wiring is checked with nothing started.
namespace test_sketch4 {
bool test() {
    const jumper::TestApplication app{jumper::Config::of({}), jumper::starters::async, jumper::starters::web, owner_api};
    const std::vector<jumper::Fault> faults = app.check();
    return faults.size() == 1 && faults.front().code == jumper::codes::missing_component;
}
} // namespace test_sketch4

// 5. Time that the test moves.
namespace test_sketch5 {
bool test() {
    jumper::TestClock clock;
    jumper::TestApplication app{jumper::Config::of({}), jumper::starters::async, jumper::starters::web, owners, owner_api};
    app.replace<jumper::Clock>(clock);
    app.start();
    clock.advance(std::chrono::hours{1});
    return app.get("/owners/1").status() == 404;
}
} // namespace test_sketch5

// 6. The log lines of one level, and of the stop.
namespace test_sketch6 {
bool test() {
    jumper::TestApplication app{jumper::Config::of({{"logging.level.root", "debug"}}), jumper::starters::async, jumper::starters::web, owners, owner_api};
    app.start();
    app.stop();
    const std::vector<jumper::LoggedLine> lines = app.log_lines();
    return std::ranges::none_of(lines, [](const jumper::LoggedLine& line) { return line.level == jumper::Level::error; });
}
} // namespace test_sketch6

// 7. The spans of a request, and one attribute.
namespace test_sketch7 {
bool test() {
    jumper::TestApplication app{jumper::Config::of({}), jumper::starters::async, jumper::starters::web, jumper::starters::telemetry, owners, owner_api};
    app.start();
    const jumper::Response answer = app.get("/owners/1");
    const std::vector<jumper::RecordedSpan> spans = app.spans();
    return answer.status() == 404 && spans.size() == 1 && spans.front().name == "GET /owners/{id}" && spans.front().took.count() > 0 &&
           spans.front().attribute("http.response.status_code") == "404" && !spans.front().attribute("url.query");
}
} // namespace test_sketch7

// 8. A sum, by the values of its attributes, and the sum of a histogram.
namespace test_sketch8 {
bool test() {
    jumper::TestApplication app{jumper::Config::of({}), jumper::starters::async, jumper::starters::web, jumper::starters::telemetry, owners, owner_api};
    app.start();
    const jumper::Response first = app.get("/owners/1"), second = app.get("/nothing");
    const jumper::RecordedMetric served = app.metric("http.server.request.duration");
    double seconds = 0;
    for (const jumper::RecordedMetric::Point& point : served.points) seconds += point.sum;
    return first.status() == 404 && second.status() == 404 && served.histogram && served.count() == 2 &&
           served.count({{"http.route", "/owners/{id}"}}) == 1 && seconds > 0 && app.metric("no.such.metric").points.empty();
}
} // namespace test_sketch8

// 9. A component of the application, read by the test.
namespace test_sketch9 {
bool test() {
    jumper::TestApplication app{jumper::Config::of({}), jumper::starters::async, jumper::starters::web, jumper::starters::telemetry, owners, owner_api};
    app.start();
    return app.component<jumper::Telemetry>().dropped_spans() == 0 && app.component<jumper::HttpServer>().port() != 8080;
}
} // namespace test_sketch9

// 10. A caller with a trace of its own.
namespace test_sketch10 {
bool test() {
    jumper::TestApplication app{jumper::Config::of({}), jumper::starters::async, jumper::starters::web, jumper::starters::telemetry, owners, owner_api};
    app.start();
    const jumper::Response answer = app.send(jumper::Request{"GET", "/owners/1"}.with_header("traceparent", "00-0af7651916cd43dd8448eb211c80319c-b7ad6b7169203331-01"));
    return answer.status() == 404 && app.spans().front().trace_id == "0af7651916cd43dd8448eb211c80319c";
}
} // namespace test_sketch10
