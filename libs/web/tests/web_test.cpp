#include "check.hpp"
#include "raw_client.hpp"
#include "web/src/router.hpp"

#include <jumper/app/app.hpp>
#include <jumper/web/web.hpp>

#include <atomic>
#include <chrono>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

using namespace jumper;
using namespace std::chrono_literals;

namespace shop {
struct Line {
    std::string sku;
    int quantity = 1;
};
constexpr auto describe(jumper::type<Line>) { return fields(field<&Line::sku>(not_blank), field<&Line::quantity>(at_least(1))); }
struct Order {
    std::string name;
    std::vector<Line> lines;
};
constexpr auto describe(jumper::type<Order>) { return fields(field<&Order::name>(required), field<&Order::lines>()); }

struct Api {
    std::optional<Order> find(std::string name) {
        if (name == "none") return std::nullopt;
        if (name == "bad") throw std::runtime_error("SELECT secret FROM /etc/passwd");
        if (name == "closed") throw Problem{409, "the order is closed"};
        return Order{name + "|" + Context::current().name(), {{"a", 2}}};
    }
    std::vector<Trace> traces;
    void trace() { traces.push_back(Context::current().trace()); }
    Order fixed() { return {"fixed", {}}; }
    std::string pair_seen;
    Order pair(std::string one, std::string two) { return {one + "+" + two, {}}; }
    Order place(Order order) { return order; }
    Task<Order> change(std::string name, Order order) {
        co_await sleep_for(1ms);
        if (order.name == "throw") throw Problem{422};
        co_return Order{name + order.name + Context::current().identity().subject(), std::move(order.lines)};
    }
    void drop(std::string) {}
    Result<Order, std::runtime_error> try_it() { return std::runtime_error("in a result"); }
    Response raw(Request request) { return Response{202}.with_body(request.method() + request.body(), "text/plain"); }
    Task<> forever() { co_await sleep_for(1h); }
    Order slow_call() { throw DeadlineExceeded(codes::deadline_exceeded, "too slow", {}); }
};
} // namespace shop

namespace {
using shop::Api;

void api(Registry& app) {
    app.add<Api>();
    routes(app, [](Routes<Api>& r) {
        r.route<"GET /orders/{name}">(&Api::find);
        r.route<"PUT /orders/{name}">(&Api::change);
        r.route<"DELETE /orders/{name}">(&Api::drop);
        r.route<"GET /orders/fixed">(&Api::fixed);
        r.route<"GET /orders/{one}/{two}">(&Api::pair);
    });
    routes(app, [](Routes<Api>& r) {
        r.route<"POST /orders">(&Api::place);
        r.route<"POST /raw">(&Api::raw);
        r.route<"GET /result">(&Api::try_it);
        r.route<"GET /forever">(&Api::forever);
        r.route<"GET /slow-call">(&Api::slow_call);
        r.route<"GET /trace">(&Api::trace);
        r.route<"GET /">(&Api::fixed);
    });
}

struct Login final : Middleware {
    Task<Response> handle(Request request, Next next) override {
        const auto who = request.header("x-who");
        if (who == "nobody") co_return Problem{401};
        if (who == "twice") {
            const Response first = co_await next(request);
            co_return co_await next(std::move(request));
        }
        const Response answer = co_await jumper::with(Context::current().with_identity(Identity{who.value_or("")}), next(std::move(request)));
        co_return answer.with_header("x-login", answer.failure() ? "failed" : "fine");
    }
};
struct Outer final : Middleware {
    int order() const noexcept override { return -1; }
    Task<Response> handle(Request request, Next next) override {
        if (request.header("x-break")) throw std::runtime_error("the outer one");
        const Response answer = co_await next(std::move(request));
        co_return answer.with_header("x-outer", answer.state()->headers.back().first).with_header("x-name", Context::current().name());
    }
};

struct program {
    template <class... M> explicit program(M... modules) : app(Config::of({{"logging.level.root", "off"}, {"server.port", "0"}, {"jumper.async.loops", "2"}, {"jumper.stop.timeout", "1500ms"}}), starters::async, starters::web, modules...) {
        app.start();
        client = std::make_unique<raw_client>(app.component<HttpServer>().port());
    }
    raw_answer ask(std::string_view line, std::string_view lines = {}, std::string_view body = {}) {
        client->send(std::string(line) + " HTTP/1.1\r\nhost: a\r\n" + std::string(lines) + (body.empty() ? "" : "content-length: " + std::to_string(body.size()) + "\r\n") + "\r\n" + std::string(body));
        return client->answer(10s, !line.starts_with("HEAD"));
    }
    Application app;
    std::unique_ptr<raw_client> client;
};
constexpr std::string_view json = "content-type: application/json\r\n";

void which_route_answers() {
    program one(api);
    const raw_answer found = one.ask("GET /orders/a%20b");
    CHECK_EQ(found.status, 200);
    CHECK_EQ(found.header("content-type"), "application/json");
    CHECK_EQ(found.body, "{\"name\":\"a b|GET /orders/{name}\",\"lines\":[{\"sku\":\"a\",\"quantity\":2}]}");
    CHECK_EQ(one.ask("GET /orders/fixed").body, "{\"name\":\"fixed\",\"lines\":[]}");
    CHECK_EQ(one.ask("GET /").body, "{\"name\":\"fixed\",\"lines\":[]}");
    CHECK_EQ(one.ask("GET /orders/x/y%25").body, "{\"name\":\"x+y%\",\"lines\":[]}");
    CHECK_EQ(one.ask("DELETE /orders/x").status, 204);
    CHECK_EQ(one.ask("HEAD /orders/fixed").header("content-length"), "27");
    for (const std::string_view path : {"/Orders/x", "/orders/x/", "/orders//x", "/orders/x/y/z", "/orders/..", "/orders/x/.", "/nothing", "//"}) {
        const raw_answer missing = one.ask("GET " + std::string(path));
        CHECK_EQ(missing.status, 404);
        CHECK_EQ(missing.header("content-type"), "application/problem+json");
    }
    CHECK_EQ(one.ask("GET /orders/").body, "{\"title\":\"Not Found\",\"status\":404,\"detail\":\"There is nothing at this path.\",\"instance\":\"/orders/\"}");
    const raw_answer wrong = one.ask("PATCH /orders/fixed");
    CHECK_EQ(wrong.status, 405);
    CHECK_EQ(wrong.header("allow"), "GET,PUT,DELETE");
    CHECK_EQ(one.ask("BREW /orders").header("allow"), "POST");
    const raw_answer options = one.ask("OPTIONS /orders/x");
    CHECK(options.status == 200 && options.body.empty());
    CHECK_EQ(options.header("allow"), "GET,HEAD,PUT,DELETE,OPTIONS");
}

void values_that_are_refused() {
    program one(api);
    CHECK_EQ(one.ask("POST /orders", json, R"({"name":"n","lines":[{"sku":"a","quantity":3}]})").body, R"({"name":"n","lines":[{"sku":"a","quantity":3}]})");
    const raw_answer bad = one.ask("POST /orders", json, R"({"lines":[{"sku":" ","quantity":"SECRET"}]})");
    CHECK_EQ(bad.status, 400);
    CHECK_EQ(bad.body, "{\"title\":\"Bad Request\",\"status\":400,\"detail\":\"The request holds a value that is not allowed.\",\"instance\":\"/orders\",\"errors\":["
                       "{\"field\":\"name\",\"rule\":\"required\"},{\"field\":\"lines[0].sku\",\"rule\":\"not_blank\"},{\"field\":\"lines[0].quantity\",\"rule\":\"whole_number\"}]}");
    for (const std::string_view body : {"{", "", "null", "[]", "{\"name\":\"a\"} x"}) {
        const raw_answer broken = one.ask("POST /orders", json, body);
        CHECK_EQ(broken.status, 400);
        CHECK(broken.body.find("errors") == std::string::npos);
    }
    CHECK_EQ(one.ask("PUT /orders/a", json, "{}").status, 400); // An awaiting handler.
    // The lists of one body hold 10,000 items together, and the handler never sees one more. No entry names a field.
    const auto items = [](std::size_t count) {
        std::string out = "{\"name\":\"a\",\"x\":[0";
        for (std::size_t at = 1; at < count; ++at) out += ",0";
        return out + "]}";
    };
    for (const std::string_view line : {"POST /orders", "PUT /orders/a"}) {
        CHECK_EQ(one.ask(line, json, items(10'000)).status, 200);
        const raw_answer many = one.ask(line, json, items(10'001));
        CHECK(many.status == 400 && many.body.find("errors") == std::string::npos);
    }
    const raw_answer no_json = one.ask("POST /orders", "content-type: text/plain\r\n", "{");
    CHECK(no_json.status == 415 && no_json.header("accept") == "application/json, application/*+json");
    CHECK_EQ(one.ask("POST /orders", "", "{").status, 415);
    CHECK_EQ(one.ask("POST /orders", "content-type: Application/x+JSON ; charset=utf-8\r\n", "{\"name\":\"a\"}").status, 200);
    const std::vector<std::pair<std::string_view, int>> accepts = {{"text/html", 406}, {"*/*", 200}, {"text/html, application/*;q=0.1", 200}, {"application/json;q=0", 406},
                                                                    {"application/json; Q=0.000", 406}, {"application/json;v=1;q=0.0", 406}, {"text/*, a/b+json", 200}, {"", 406}};
    for (const auto& [accept, status] : accepts) CHECK_EQ(one.ask("GET /orders/a", "accept: " + std::string(accept) + "\r\n").status, status);
    CHECK_EQ(one.ask("POST /raw", "accept: x/y\r\n", "body").body, "POSTbody");
}

void failures() {
    program one(api);
    CHECK_EQ(one.ask("GET /orders/none").status, 404);
    const raw_answer broken = one.ask("GET /orders/bad");
    CHECK_EQ(broken.status, 500);
    CHECK_EQ(broken.body, "{\"title\":\"Internal Server Error\",\"status\":500,\"instance\":\"/orders/bad\"}"); // Not a word of the exception.
    CHECK_EQ(one.ask("GET /orders/closed").body, "{\"title\":\"Conflict\",\"status\":409,\"detail\":\"the order is closed\",\"instance\":\"/orders/closed\"}");
    CHECK_EQ(one.ask("GET /result").status, 500);
    CHECK_EQ(one.ask("GET /slow-call").status, 504);
    CHECK_EQ(one.ask("PUT /orders/a", json, "{\"name\":\"throw\"}").status, 422);
    CHECK_THROWS(Error, Problem{200});
}

void middlewares() {
    program one(api, [](Registry& app) {
        app.add<Login>().as<Middleware>();
        app.add<Outer>().as<Middleware>();
    });
    const raw_answer fine = one.ask("PUT /orders/a", "x-who: ann\r\n" + std::string(json), "{\"name\":\"b\"}");
    CHECK_EQ(fine.body, "{\"name\":\"abann\",\"lines\":[]}");
    CHECK_EQ(fine.header("x-login"), "fine");
    CHECK_EQ(fine.header("x-outer"), "x-login"); // The outer one saw the header of the inner one.
    CHECK_EQ(fine.header("x-name"), "PUT /orders/{name}");
    CHECK_EQ(one.ask("GET /orders/a", "x-who: nobody\r\n").status, 401);
    const raw_answer failed = one.ask("GET /orders/bad");
    CHECK(failed.status == 500 && failed.header("x-login") == "failed" && failed.body.find("/orders/bad\"}") != std::string::npos);
    CHECK_EQ(one.ask("GET /orders/a", "x-who: twice\r\n").status, 500); // JUMPER-WEB-0004.
    CHECK_EQ(one.ask("GET /orders/a", "x-break: 1\r\n").status, 500);
    const raw_answer nowhere = one.ask("GET /nowhere");
    CHECK(nowhere.status == 404 && nowhere.header("x-login") == "fine" && nowhere.header("x-name").empty());
}

std::string codes_of(const StartupFailed& failed) {
    std::string out;
    for (const Fault& fault : failed.faults()) out += std::string(fault.code.text()) + " ";
    return out;
}
void faults_of_the_start() {
    const Config silent = Config::of({{"logging.level.root", "off"}, {"server.port", "0"}});
    Application forgotten(silent, starters::async, starters::web, api, [](Registry& app) { app.add<Login>(); });
    const auto open = CHECK_THROWS(StartupFailed, forgotten.start());
    CHECK_EQ(codes_of(*open), "JUMPER-APP-0002 JUMPER-WEB-0003 ");
    CHECK(open->faults().back().detail("middleware")->value.ends_with("Login"));
    Application same(silent, starters::async, starters::web, api, [](Registry& app) {
        routes(app, [](Routes<Api>& r) {
            r.route<"GET /orders/{other}">(&Api::find);
            r.route<"GET /a/{b}">(&Api::find);
            r.route<"GET /{a}/b">(&Api::find);
            r.route<"GET /{a}/bc">(&Api::find); // Longer than the first of the two, so it wins and is no rival.
        });
    });
    const auto twice = CHECK_THROWS(StartupFailed, same.start());
    CHECK(codes_of(*twice).find("JUMPER-WEB-0001") != std::string::npos && codes_of(*twice).find("JUMPER-WEB-0002") != std::string::npos);
    CHECK_EQ(twice->faults().size(), 3u);
    Application none(silent, starters::async, api);
    CHECK(none.check().size() == 2 && none.check()[0].detail("wanted")->value.ends_with("web_starter"));
}

void traces() {
    using jumper::detail::trace_of;
    const std::string good = "00-4bf92f3577b34da6a3ce929d0e0e4736-00f067aa0ba902b7-01";
    const Trace read = trace_of(good).value();
    CHECK(read.trace_id[0] == 0x4B && read.trace_id[15] == 0x36 && read.span_id[1] == 0xF0 && read.flags == 1);
    CHECK(trace_of("cc-" + good.substr(3) + "-more") == read);
    for (std::string wrong : {good + "-x", good.substr(0, 54), "ff" + good.substr(2), "0" + good, "00-" + std::string(32, '0') + good.substr(35), good.substr(0, 36) + std::string(16, '0') + "-01",
                              good.substr(0, 53) + "0x", std::string("00-4BF92f3577b34da6a3ce929d0e0e4736-00f067aa0ba902b7-01"), "00_" + good.substr(3), good + ", " + good, std::string()})
        CHECK(!trace_of(wrong));
    CHECK(!trace_of(std::nullopt));
    // A request without a good one has a trace all the same: its log lines need it.
    program one(api);
    for (const std::string& lines : {"traceparent: " + good + "\r\n", std::string("traceparent: x\r\n"), std::string()}) CHECK_EQ(one.ask("GET /trace", lines).status, 204);
    const std::vector<Trace>& seen = one.app.component<Api>().traces;
    CHECK(seen.size() == 3 && seen[0] == read && seen[1] && seen[2] && seen[1].trace_id != seen[2].trace_id && seen[1].flags == 0);
}

// Many requests at once, plain and awaiting, and then a stop with work in flight.
void many_requests() {
    program one(api);
    std::atomic<int> wrong = 0;
    {
        std::vector<std::jthread> clients;
        for (int at = 0; at < 8; ++at) {
            clients.emplace_back([&, at] {
                raw_client client(one.app.component<HttpServer>().port());
                for (int count = 0; count < 200; ++count) {
                    const std::string name = std::to_string(at) + "-" + std::to_string(count);
                    if (count % 2 == 0) client.send("GET /orders/" + name + " HTTP/1.1\r\nhost: a\r\n\r\n");
                    else client.send("PUT /orders/" + name + " HTTP/1.1\r\nhost: a\r\ncontent-type: application/json\r\ncontent-length: 12\r\n\r\n{\"name\":\"-\"}");
                    if (client.answer().body.find("\"" + name + (count % 2 == 0 ? "|" : "-")) == std::string::npos) ++wrong;
                }
            });
        }
    }
    CHECK_EQ(wrong.load(), 0);
    one.client->send("GET /forever HTTP/1.1\r\nhost: a\r\n\r\n");
    std::this_thread::sleep_for(50ms);
    std::jthread stops([&one] { one.app.stop(); });
    CHECK_EQ(one.client->answer().status, 503);
}

} // namespace

int main(int argc, char** argv) {
    return check::run(argc, argv, {{"which_route_answers", which_route_answers}, {"values_that_are_refused", values_that_are_refused}, {"failures", failures}, {"middlewares", middlewares},
                                   {"faults_of_the_start", faults_of_the_start}, {"traces", traces}, {"many_requests", many_requests}});
}
