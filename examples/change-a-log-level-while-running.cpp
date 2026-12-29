// Task: change the level of a logger while the service runs (OPS-05). A test.
//
// The level of a logger is the one action of the management endpoints. It is off until the settings allow it, because
// whoever reaches the port can then make the service write everything, or nothing. Switch it on only where a proxy
// or a network rule keeps strangers from `/actuator/loggers`.
//
//     management:
//       endpoints:
//         web:
//           exposure:
//             include: health,loggers
//       endpoint:
//         loggers:
//           access: unrestricted
//
//     curl -X POST localhost:8080/actuator/loggers/shop.Billing -H 'content-type: application/json' -d '{"configuredLevel":"DEBUG"}'
#include <jumper/async/async.hpp>
#include <jumper/jumper.hpp>
#include <jumper/ops/ops.hpp>
#include <jumper/test/test.hpp>
#include <jumper/web/web.hpp>

#include <algorithm>
#include <cstdio>
#include <vector>

class Billing {
public:
    explicit Billing(jumper::Logger& log) : log_(log) {} // the logger is named "Billing"
    jumper::Response bill(long long id) {
        log_.debug("looking up order {order}", id);
        return jumper::Response{204};
    }

private:
    jumper::Logger& log_;
};

void billing(jumper::Registry& app) {
    app.add<Billing>(jumper::deps<jumper::Logger>{});
    jumper::routes(app, [](jumper::Routes<Billing>& r) { r.route<"POST /bills/{id}">(&Billing::bill); });
}

jumper::Config open_settings() {
    return jumper::Config::of({{"management.endpoints.web.exposure.include", "health,loggers"},
                               {"management.endpoint.loggers.access", "unrestricted"},
                               {"logging.level.root", "info"}});
}

jumper::Request level(jumper::TestApplication& app, const char* body) {
    return app.request("POST", "/actuator/loggers/Billing").with_body(body, "application/json");
}

bool a_debug_line_appears_after_the_level_was_changed() {
    jumper::TestApplication app{open_settings(), jumper::starters::async, jumper::starters::web, jumper::starters::ops, billing};
    app.start();
    if (app.send(app.request("POST", "/bills/7")).status() != 204) return false;
    if (std::ranges::count(app.log_lines(), "looking up order {order}", &jumper::LoggedLine::message) != 0) return false; // held back at `info`

    if (app.send(level(app, R"({"configuredLevel":"DEBUG"})")).status() != 204) return false;
    const jumper::Json now = jumper::Json::parse(app.get("/actuator/loggers/Billing").body()).value();
    if (now["configuredLevel"].as_text() != "DEBUG" || now["effectiveLevel"].as_text() != "DEBUG") return false;

    if (app.send(app.request("POST", "/bills/7")).status() != 204) return false;
    const std::vector<jumper::LoggedLine> lines = app.log_lines();
    const auto line = std::ranges::find(lines, "looking up order {order}", &jumper::LoggedLine::message);
    return line != lines.end() && line->level == jumper::Level::debug && line->value("order") == "7";
}

// What a caller gets who may not, or who asks wrongly. Each refusal is a problem document.
bool a_wrong_call_is_refused() {
    jumper::TestApplication closed{jumper::Config::of({{"management.endpoints.web.exposure.include", "health,loggers"}}), jumper::starters::async,
                                   jumper::starters::web, jumper::starters::ops, billing};
    closed.start();
    const jumper::Response read_only = closed.send(level(closed, R"({"configuredLevel":"DEBUG"})")); // the default: reading only
    if (read_only.status() != 405 || read_only.header("allow") != "GET") return false;

    jumper::TestApplication app{open_settings(), jumper::starters::async, jumper::starters::web, jumper::starters::ops, billing};
    app.start();
    const jumper::Request as_text = app.request("POST", "/actuator/loggers/Billing").with_body(R"({"configuredLevel":"DEBUG"})", "text/plain");
    return app.send(level(app, R"({"configuredLevel":"LOUD"})")).status() == 400 && // no such level
           app.send(as_text).status() == 415 &&                                     // a form of a page in a browser cannot send JSON
           app.get("/actuator/loggers/no.such.logger").status() == 404 &&      // nobody asked for that logger
           app.get("/actuator/metrics").status() == 404;                       // not in the list to include
}

int main() {
    int failed = 0;
    if (!a_debug_line_appears_after_the_level_was_changed()) ++failed, std::puts("no debug line after the level was changed");
    if (!a_wrong_call_is_refused()) ++failed, std::puts("a wrong call is not refused");
    return failed;
}
