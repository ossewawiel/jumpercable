#include "check.hpp"
#include "raw_client.hpp"

#include <jumper/app/app.hpp>
#include <jumper/async/async.hpp>
#include <jumper/http/http.hpp>
#include <jumper/log/log.hpp>
#include <jumper/ops/ops.hpp>
#include <jumper/web/web.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace jumper;
using namespace std::chrono_literals;

namespace shop {
// A check that does what the test says. One test runs at a time.
struct {
    std::mutex mutex;
    std::condition_variable changed;
    std::string does;
    std::string thread;
    std::atomic<int> runs = 0, inside = 0, most = 0;
    void say(const char* what) {
        {
            const std::lock_guard lock(mutex);
            does = what;
        }
        changed.notify_all();
    }
} stock;

class Stock : public HealthCheck {
public:
    std::string_view name() const noexcept override { return "stock"; }
    Health check() override {
        ++stock.runs;
        stock.most = std::max(stock.most.load(), ++stock.inside);
        struct leaves {
            ~leaves() { --stock.inside; }
        } const at_the_end;
        std::unique_lock lock(stock.mutex);
        CHECK(Context::current().time_left().has_value());
        if (stock.does == "hang") stock.changed.wait(lock, [] { return stock.does != "hang"; });
        if (stock.does == "wait") {
            lock.unlock();
            std::this_thread::sleep_for(100ms);
            return Health::up().with("free", 5).with("mode", "a \"b\"").with("ok", true);
        }
        if (stock.does == "down") return Health::down().with("why", "empty");
        if (stock.does == "throw") throw std::runtime_error("SELECT secret");
        if (stock.does == "error") throw Error(Code{"SHOP-1"}, "secret", {});
        if (stock.does == "off") return Health::out_of_service();
        if (stock.does == "unknown") return Health::unknown();
        return Health::up();
    }
};
struct Work {
    void block() {
        std::unique_lock lock(stock.mutex);
        stock.changed.wait(lock, [] { return stock.does == "go"; });
    }
};
template <int N> class Named : public HealthCheck {
public:
    static inline std::string text;
    std::string_view name() const noexcept override { return text; }
    Health check() override { return Health::up(); }
};
} // namespace shop

namespace {

void checks(Registry& app) {
    app.add<shop::Stock>().as<HealthCheck>();
    app.add<shop::Work>();
    routes(app, [](Routes<shop::Work>& r) { r.route<"GET /block">(&shop::Work::block); });
}
using setting = std::pair<std::string_view, std::string_view>;
struct program {
    explicit program(std::initializer_list<setting> more = {}, void (*parts)(Registry&) = checks)
        : app(Config::of({{"server.port", "0"}, {"logging.level.root", "off"}, {"jumper.async.loops", "1"}, {"jumper.health.cache", "0ms"}}).with(more), starters::async, starters::web, starters::ops,
              parts) {
        shop::stock.say("up");
        shop::stock.runs = 0;
        shop::stock.most = 0;
        app.start();
        port = app.component<HttpServer>().port();
    }
    ~program() {
        shop::stock.say("go");
        app.stop();
    }
    raw_answer get(const std::string& path) {
        raw_client client(port);
        client.send("GET " + path + " HTTP/1.1\r\nhost: a\r\n\r\n");
        return client.answer();
    }
    std::string text(const std::string& path) {
        const raw_answer got = get(path);
        CHECK_EQ(got.header("content-type"), got.status == 404 ? "application/problem+json" : "application/json");
        return std::to_string(got.status) + " " + got.body;
    }
    Application app;
    int port = 0;
};
const std::string groups = R"(,"groups":["liveness","readiness"]})";

void the_answers() {
    program one;
    CHECK_EQ(one.text("/actuator/health/liveness"), R"(200 {"status":"UP"})");
    CHECK_EQ(one.text("/actuator/health/readiness"), R"(200 {"status":"UP"})");
    CHECK_EQ(shop::stock.runs.load(), 0); // The settings do not name the check.
    CHECK_EQ(one.text("/actuator/health"), R"(200 {"status":"UP")" + groups);
    CHECK_EQ(shop::stock.runs.load(), 1);
    CHECK_EQ(one.get("/actuator/health/stock").status, 404); // Details are not shown.
    CHECK_EQ(one.get("/actuator").status, 404);

    one.app.component<Availability>().broken("a test");
    CHECK_EQ(one.text("/actuator/health/liveness"), R"(503 {"status":"DOWN"})");
    CHECK_EQ(one.text("/actuator/health"), R"(503 {"status":"DOWN")" + groups);
}
void while_it_stops() {
    program one({{"jumper.stop.delay", "400ms"}});
    std::jthread stops([&] { one.app.stop(); });
    std::this_thread::sleep_for(100ms);
    CHECK_EQ(one.text("/actuator/health/readiness"), R"(503 {"status":"OUT_OF_SERVICE"})");
    CHECK_EQ(one.text("/actuator/health"), R"(503 {"status":"OUT_OF_SERVICE")" + groups);
    CHECK_EQ(one.text("/actuator/health/liveness"), R"(200 {"status":"UP"})");
}
void with_details() {
    program one({{"management.endpoint.health.show-details", "always"}, {"management.endpoint.health.group.readiness.include", "readinessState,stock"}});
    const auto stock = [&](const char* does) {
        shop::stock.say(does);
        return one.text("/actuator/health/stock");
    };
    CHECK_EQ(stock("up"), R"(200 {"status":"UP"})");
    CHECK_EQ(stock("wait"), R"(200 {"status":"UP","details":{"free":5,"mode":"a \"b\"","ok":true}})");
    CHECK_EQ(stock("down"), R"(503 {"status":"DOWN","details":{"why":"empty"}})");
    CHECK_EQ(stock("throw"), R"(503 {"status":"DOWN","details":{"error":"exception"}})");
    CHECK_EQ(stock("error"), R"(503 {"status":"DOWN","details":{"error":"SHOP-1"}})");
    CHECK_EQ(stock("off"), R"(503 {"status":"OUT_OF_SERVICE"})");
    CHECK_EQ(stock("unknown"), R"(200 {"status":"UNKNOWN"})");
    CHECK_EQ(one.text("/actuator/health/readiness"), R"(200 {"status":"UP","components":{"readinessState":{"status":"UP"},"stock":{"status":"UNKNOWN"}}})");
    shop::stock.say("down");
    CHECK_EQ(one.text("/actuator/health/readiness"), R"(503 {"status":"DOWN","components":{"readinessState":{"status":"UP"},"stock":{"status":"DOWN","details":{"why":"empty"}}}})");
    CHECK_EQ(one.text("/actuator/health"),
             R"(503 {"status":"DOWN","components":{"livenessState":{"status":"UP"},"readinessState":{"status":"UP"},"stock":{"status":"DOWN","details":{"why":"empty"}}})" + groups);
    CHECK_EQ(one.get("/actuator/health/readinessState").status, 404);
    CHECK_EQ(one.get("/actuator/health/none").status, 404);
}
void callers_share_a_run() {
    program one({{"management.endpoint.health.show-details", "always"}});
    shop::stock.say("wait");
    std::vector<std::jthread> callers;
    std::atomic<int> good = 0;
    for (int at = 0; at < 8; ++at) callers.emplace_back([&] { good += one.get("/actuator/health").status == 200; });
    callers.clear();
    CHECK_EQ(good.load(), 8);
    CHECK_EQ(shop::stock.most.load(), 1);
    CHECK(shop::stock.runs < 8);
}
void an_answer_is_used_again() {
    program one({{"jumper.health.cache", "300ms"}});
    for (int at = 0; at < 5; ++at) one.get("/actuator/health");
    CHECK_EQ(shop::stock.runs.load(), 1);
    std::this_thread::sleep_for(350ms);
    one.get("/actuator/health");
    CHECK_EQ(shop::stock.runs.load(), 2);
}
void a_check_that_hangs() {
    program one({{"jumper.health.timeout", "200ms"}, {"management.endpoint.health.show-details", "always"}, {"management.endpoint.health.group.readiness.include", "readinessState,stock"}});
    shop::stock.say("hang");
    const auto time = [&](const std::string& path, const std::string& wanted) {
        const auto began = std::chrono::steady_clock::now();
        CHECK_EQ(one.text(path), wanted);
        return std::chrono::steady_clock::now() - began;
    };
    const std::string down = R"(503 {"status":"DOWN","details":{"error":"timeout"}})";
    std::jthread other([&] {
        std::this_thread::sleep_for(50ms);
        CHECK(time("/actuator/health/liveness", R"(200 {"status":"UP"})") < 100ms); // It waits for nobody.
    });
    const auto took = time("/actuator/health/stock", down);
    CHECK(took >= 180ms && took < 500ms);
    CHECK(time("/actuator/health/stock", down) < 100ms); // At once, and with no second run.
    CHECK_EQ(shop::stock.runs.load(), 1);
    shop::stock.say("up");
    for (int at = 0; at < 1000 && shop::stock.inside != 0; ++at) std::this_thread::sleep_for(1ms);
    std::this_thread::sleep_for(20ms);
    CHECK_EQ(one.text("/actuator/health/stock"), R"(200 {"status":"UP"})");
}
void no_free_thread() {
    program one({{"jumper.async.plain.threads", "1"}, {"jumper.async.plain.queue", "5"}, {"jumper.health.max-age", "400ms"}, {"management.endpoint.health.show-details", "always"}});
    CHECK_EQ(one.text("/actuator/health/stock"), R"(200 {"status":"UP"})");
    std::jthread blocks([&] { one.get("/block"); });
    std::this_thread::sleep_for(50ms);
    CHECK_EQ(one.text("/actuator/health/stock"), R"(200 {"status":"UP"})"); // The last answer.
    CHECK_EQ(shop::stock.runs.load(), 1);
    std::this_thread::sleep_for(450ms);
    CHECK_EQ(one.text("/actuator/health/stock"), R"(503 {"status":"DOWN","details":{"error":"no_thread"}})");
    CHECK_EQ(one.text("/actuator/health/liveness"), R"(200 {"status":"UP"})");
    shop::stock.say("go");
    blocks.join();
    std::this_thread::sleep_for(20ms);
    CHECK_EQ(one.text("/actuator/health/stock"), R"(200 {"status":"UP"})");
}

std::string refused(std::initializer_list<setting> settings, void (*parts)(Registry&) = checks) {
    try {
        const program one(settings, parts);
    } catch (const Error& failed) {
        std::string all;
        for (const Fault& fault : failed.faults()) {
            if (fault.code == codes::start_function_failed) continue; // The line of the component that found it.
            all += (all.empty() ? "" : "|") + std::string(fault.code.text());
            for (const Fault::Detail& detail : fault.details) all += " " + detail.value;
        }
        return all;
    }
    return "started";
}
void what_stops_the_start() {
    const std::string exposed = "JUMPER-OPS-0001 management.endpoints.web.exposure.include ", group = "JUMPER-OPS-0001 management.endpoint.health.group.readiness.include ";
    CHECK_EQ(refused({{"management.endpoints.web.exposure.include", "*"}}), exposed + "* wildcard");
    CHECK_EQ(refused({{"management.endpoints.web.exposure.include", "health,beans"}}), exposed + "beans endpoint");
    CHECK_EQ(refused({{"management.endpoint.health.show-details", "when-authorized"}}), "JUMPER-OPS-0001 management.endpoint.health.show-details when-authorized details");
    CHECK_EQ(refused({{"management.endpoint.health.group.readiness.include", "readinessState,db"}}), group + "db member");
    CHECK_EQ(refused({{"management.endpoint.health.group.readiness.include", "stock"}}), group + " member");
    CHECK_EQ(refused({{"management.server.port", "9000"}}), "JUMPER-OPS-0001 management.server.port 9000 port");
    CHECK(refused({{"management.endpoint.health.group.liveness.include", "stock"}}).starts_with("JUMPER-CFG-0001"));
    // What the settings alone tell, a check finds without a start. Whether a health check has the name is known only then.
    const Application checked(Config::of({{"management.endpoints.web.exposure.include", "*"}, {"management.endpoint.health.group.readiness.include", "nobody"}, {"management.server.address", "::1"}}),
                              starters::async, starters::web, starters::ops);
    std::string found;
    for (const Fault& fault : checked.check()) found += std::string(fault.code.text()) + " " + fault.detail("why")->value + " ";
    CHECK_EQ(found, "JUMPER-OPS-0001 wildcard JUMPER-OPS-0001 port JUMPER-OPS-0001 member ");

    static constexpr auto two = [](Registry& app) {
        app.add<shop::Named<1>>().as<HealthCheck>();
        app.add<shop::Named<2>>().as<HealthCheck>();
    };
    const auto named = [](const char* first, const char* second) {
        shop::Named<1>::text = first;
        shop::Named<2>::text = second;
        return refused({}, +two);
    };
    CHECK_EQ(named("a", "b-2"), "started");
    CHECK_EQ(named("a", "readiness"), "JUMPER-OPS-0002 readiness shop::Named<2> taken");
    CHECK_EQ(named("Bad", "2b"), "JUMPER-OPS-0002 Bad shop::Named<1> letters|JUMPER-OPS-0002 2b shop::Named<2> letters");
    CHECK_EQ(named("a", "a"), "JUMPER-OPS-0002 a shop::Named<1> shop::Named<2> twice");
    CHECK_EQ(refused({}, [](Registry& app) { app.add<shop::Stock>(); }), "JUMPER-OPS-0003 shop::Stock");
}

} // namespace

int main(int argc, char** argv) {
    return check::run(argc, argv,
                      {{"the answers", the_answers},
                       {"while it stops", while_it_stops},
                       {"with details", with_details},
                       {"callers share a run", callers_share_a_run},
                       {"an answer is used again", an_answer_is_used_again},
                       {"a check that hangs", a_check_that_hangs},
                       {"no free thread", no_free_thread},
                       {"what stops the start", what_stops_the_start}});
}
