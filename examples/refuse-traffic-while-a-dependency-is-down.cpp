// Task: take a service out of traffic while something that it needs is down (OPS-01). A failure.
//
// The check `warehouse` is declared for readiness. While the warehouse does not answer, readiness is 503 and the
// platform sends no traffic. Liveness stays 200: a restart would not bring the warehouse back.
// The caller of a probe learns the status and nothing else. What went wrong is in the log.
#include <jumper/async/async.hpp>
#include <jumper/jumper.hpp>
#include <jumper/ops/ops.hpp>
#include <jumper/test/test.hpp>
#include <jumper/web/web.hpp>

#include <cstdio>
#include <string>
#include <string_view>

struct WarehouseSettings {
    std::string url;
};
constexpr auto describe(jumper::type<WarehouseSettings>) { return jumper::fields(jumper::field<&WarehouseSettings::url>(jumper::required)); }

class Warehouse : public jumper::HealthCheck {
public:
    Warehouse(jumper::HttpClient& http, const WarehouseSettings& settings) : http_(http), url_(settings.url) {}
    std::string_view name() const noexcept override { return "warehouse"; }
    // A call that gets no answer throws. That is `down`, and the log gets the code of the fault: JUMPER-HTTP-0001.
    jumper::Health check() override { return http_.get(url_ + "/ping").status() == 200 ? jumper::Health::up() : jumper::Health::down(); }

private:
    jumper::HttpClient& http_;
    std::string url_;
};

void shop_parts(jumper::Registry& app) {
    app.settings<WarehouseSettings>("warehouse");
    app.add<Warehouse>(jumper::deps<jumper::HttpClient, WarehouseSettings>{}).as<jumper::HealthCheck>();
}

// The warehouse of the test: a second application in the same process, with one route.
class Ping {
public:
    jumper::Response ping() { return jumper::Response{200}; }
};
void warehouse_parts(jumper::Registry& app) {
    app.add<Ping>();
    jumper::routes(app, [](jumper::Routes<Ping>& r) { r.route<"GET /ping">(&Ping::ping); });
}

bool readiness_follows_the_warehouse_and_liveness_does_not() {
    jumper::TestApplication warehouse{jumper::Config::of({}), jumper::starters::async, jumper::starters::web, warehouse_parts};
    warehouse.start();
    const std::string url = warehouse.url();
    jumper::TestApplication app{jumper::Config::of({{"warehouse.url", url},
                                                    {"management.endpoint.health.group.readiness.include", "readinessState,warehouse"},
                                                    {"jumper.health.cache", "0"}}), // ask the check for every probe, so that the test need not wait
                                jumper::starters::async, jumper::starters::web, jumper::starters::http_client, jumper::starters::ops, shop_parts};
    app.start();
    if (app.get("/actuator/health/readiness").status() != 200) return false;

    warehouse.stop(); // the warehouse is gone
    const jumper::Response ready = app.get("/actuator/health/readiness");
    const jumper::Response alive = app.get("/actuator/health/liveness");
    const jumper::Response whole = app.get("/actuator/health");
    return ready.status() == 503 && jumper::Json::parse(ready.body()).value()["status"].as_text() == "DOWN" && // and no word about the reason
           alive.status() == 200 && whole.status() == 503;
}

int main() {
    int failed = 0;
    if (!readiness_follows_the_warehouse_and_liveness_does_not()) ++failed, std::puts("readiness does not follow the warehouse");
    return failed;
}
