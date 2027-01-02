// Spans of the program, the span of a request, and a collector that is good, slow, gone or that lies.
#include "check.hpp"
#include "fake_collector.hpp"
#include "raw_client.hpp"

#include "telemetry/src/otlp.hpp"
#include "telemetry/src/recorder.hpp"
#include "telemetry/src/settings.hpp"

#include <jumper/app/app.hpp>
#include <jumper/async/async.hpp>
#include <jumper/telemetry/telemetry.hpp>
#include <jumper/web/web.hpp>

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <new>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic ignored "-Wmismatched-new-delete" // It takes the two operators below for a fault, once they are inlined.
#endif
#if defined(__clang__)
#if __has_feature(thread_sanitizer)
#define JUMPER_TEST_CANNOT_REPLACE_NEW // It brings a `new` of its own, and refuses a second one. The same sanitizer of GCC takes it.
#endif
#endif
#ifndef JUMPER_TEST_CANNOT_REPLACE_NEW
// No memory is left for anything of this size or more, and how often somebody asked for it.
static constexpr std::size_t no_limit = static_cast<std::size_t>(-1);
static std::atomic<std::size_t> memory_ends_at = no_limit, refused_memory = 0;
static thread_local bool has_memory = false; // This thread always gets some.
void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
    if (size < memory_ends_at || has_memory) return std::malloc(size);
    ++refused_memory;
    return nullptr;
}
void* operator new(std::size_t size) {
    if (void* const made = operator new(size, std::nothrow)) return made;
    throw std::bad_alloc();
}
void operator delete(void* of) noexcept { std::free(of); }
void operator delete(void* of, std::size_t) noexcept { std::free(of); }
#endif

using namespace jumper;
using namespace std::chrono_literals;
namespace inner = jumper::detail;
using clock_ = std::chrono::steady_clock;

namespace {

inline constexpr Code sold_out{"SHOP-0001"};
#if defined(_WIN32)
constexpr bool is_windows = true;
#else
constexpr bool is_windows = false;
#endif

struct Shop {
    explicit Shop(Telemetry& given) : telemetry(given) {}
    Telemetry& telemetry;
    Response find(std::string id) {
        return telemetry.span("find order", [&] {
            Span::current().set("shop.id", id);
            return Response{200};
        });
    }
    Task<Response> wait(std::string id) {
        co_return co_await telemetry.span("wait for it", [](std::string of) -> Task<Response> {
            co_await sleep_for(1ms);
            Span::current().set("shop.id", of);
            co_await blocking([] { Span::current().set("shop.blocked", true); });
            co_return Response{200};
        }(std::move(id)));
    }
    Response fail() {
        return telemetry.span("fail", []() -> Response { throw std::runtime_error("a secret of the program"); });
    }
    Task<> forever() { co_await sleep_for(1h); }
};
// Components are destroyed after the last stop function, so this sees what was dropped in all.
std::uint64_t dropped_in_all = 0;
struct Counted {
    explicit Counted(Telemetry& given) : telemetry(given) {}
    ~Counted() { dropped_in_all = telemetry.dropped_spans(); }
    Telemetry& telemetry;
};
void shop(Registry& app) {
    app.add<Counted>(deps<Telemetry>{});
    app.add<Shop>(deps<Telemetry>{});
    routes(app, [](Routes<Shop>& r) {
        r.route<"GET /orders/{id}">(&Shop::find);
        r.route<"GET /wait/{id}">(&Shop::wait);
        r.route<"GET /fail">(&Shop::fail);
        r.route<"GET /forever">(&Shop::forever);
    });
}

using settings = std::initializer_list<std::pair<std::string_view, std::string_view>>;
struct program {
    program(const std::string& address, settings more = {})
        : app(Config::of({{"logging.level.root", "off"}, {"server.port", "0"}, {"server.address", "127.0.0.1"}, {"jumper.async.loops", "2"}, {"jumper.stop.timeout", "3s"},
                          {"otel.exporter.otlp.endpoint", address}, {"otel.service.name", "the shop"}, {"otel.metrics.exporter", "none"}, {"otel.bsp.schedule.delay", "20ms"}})
                  .with(more),
              starters::async, starters::web, starters::telemetry, shop) {
        app.start();
    }
    ~program() { app.stop(); }
    Telemetry& telemetry() { return app.component<Telemetry>(); }
    EventLoops& loops() { return app.component<EventLoops>(); }
    int port() { return app.component<HttpServer>().port(); }
    int get(const std::string& path, const std::string& lines = {}, const std::string& method = "GET") {
        raw_client client(port());
        client.send(method + " " + path + " HTTP/1.1\r\nhost: shop.example:8443\r\nconnection: close\r\n" + lines + "\r\n");
        return client.answer(10s, method != "HEAD").status;
    }
    Application app;
};
const fake::span& named(const std::vector<fake::span>& all, std::string_view name) {
    static const fake::span none;
    for (const fake::span& one : all)
        if (one.name == name) return one;
    check::failed(__FILE__, __LINE__, "no span " + std::string(name));
    return none;
}

// ---- The settings.

std::string refused(const inner::otel_settings& all, const std::string& arg = {}) {
    try {
        static_cast<void>(inner::plan_of(all, {arg}, {}));
    } catch (const Error& failed) {
        std::string out;
        for (const Fault& one : failed.faults()) out += (out.empty() ? "" : " ") + one.detail("key")->value + "=" + (one.detail("why") ? one.detail("why")->value : one.detail("type")->value) + ":" + one.detail("value")->value;
        CHECK(failed.report().find("s3cret") == std::string::npos);
        return out;
    }
    return "good";
}
void settings_of_all_kinds() {
    inner::otel_settings good;
    good.metrics.exporter = "none";
    const inner::telemetry_plan plain = inner::plan_of(good, {}, {});
    CHECK(plain.host == "localhost" && plain.port == "4318" && plain.path == "/v1/traces");
    CHECK(plain.queue == 2048 && plain.batch == 512 && plain.delay == 5s && plain.timeout == 10s);
    CHECK(plain.records && plain.sends && plain.follows_caller && plain.sampler.asks_the_caller && plain.sampler.below == std::uint64_t{1} << 63);
    CHECK(plain.resource.front().first == "service.name" && plain.resource.front().second.starts_with("unknown_service:telemetry-test"));

    const auto with = [&good](auto change) {
        inner::otel_settings all = good;
        change(all);
        return all;
    };
    using all_settings = inner::otel_settings;
    CHECK_EQ(refused(inner::otel_settings{}), "otel.metrics.exporter=exporter:otlp"); // Silence means that metrics go out.
    for (const auto& [address, why] : std::vector<std::pair<std::string, std::string>>{{"https://host:4318/s3cret", "tls:https://host:4318"},
                                                                                         {"http://me:s3cret@host", "address:******"},
                                                                                         {"https://me:s3cret@host", "tls:******"},
                                                                                         {"grpc://host", "address:******"},
                                                                                         {"host:4318", "address:******"},
                                                                                         {"http://", "address:******"},
                                                                                         {"http://host:0", "address:******"},
                                                                                         {"http://host:70000", "address:******"},
                                                                                         {"http://ho\r\nst", "address:******"},
                                                                                         {"http://[::1", "address:******"},
                                                                                         {"http://host/a?key=s3cret", "address:http://host"}})
        CHECK_EQ(refused(with([&a = address](all_settings& all) { all.exporter.otlp.endpoint = a; })), "otel.exporter.otlp.endpoint=" + why);
    CHECK_EQ(refused(with([](all_settings& all) { all.exporter.otlp.protocol = "grpc"; })), "otel.exporter.otlp.protocol=protocol:grpc");
    CHECK_EQ(refused(with([](all_settings& all) { all.exporter.otlp.compression = "gzip"; })), "otel.exporter.otlp.compression=compression:gzip");
    CHECK_EQ(refused(with([](all_settings& all) { all.traces.exporter = "console"; })), "otel.traces.exporter=exporter:console");
    CHECK_EQ(refused(with([](all_settings& all) { all.traces.sampler = "parentbased_jaeger"; })), "otel.traces.sampler=sampler:parentbased_jaeger");
    for (const char* const share : {"1.1", "-0.1", "nan", "a tenth"})
        CHECK_EQ(refused(with([](all_settings& all) { all.traces.sampler = "traceidratio"; }), share), std::string("otel.traces.sampler.arg=ratio:") + share);
    CHECK_EQ(refused(with([](all_settings& all) { all.propagators = "b3,baggage"; })), "otel.propagators=propagator:b3,baggage");
    CHECK_EQ(refused(with([](all_settings& all) { all.exporter.otlp.headers = "api-key"; })), "otel.exporter.otlp.headers=pairs:******");
    CHECK_EQ(refused(with([](all_settings& all) { all.exporter.otlp.headers = "key=s3cret%0d%0ax: y"; })), "otel.exporter.otlp.headers=pairs:******");
    CHECK_EQ(refused(with([](all_settings& all) { all.resource.attributes = "a=%2"; })), "otel.resource.attributes=pairs:a=%2");
    CHECK_EQ(refused(with([](all_settings& all) { all.bsp.max.to_export.batch.size = "3000"; })), "otel.bsp.max.export.batch.size=batch:3000");
    CHECK_EQ(refused(with([](all_settings& all) { all.bsp.max.queue.size = "0"; })), "otel.bsp.max.queue.size=number from 1 to 1000000:0");
    CHECK_EQ(refused(with([](all_settings& all) { all.bsp.schedule.delay = "soon"; all.exporter.otlp.timeout = "-1"; })), "otel.exporter.otlp.timeout=duration above zero:-1 otel.bsp.schedule.delay=duration above zero:soon");

    const inner::telemetry_plan rich = inner::plan_of(with([](all_settings& all) {
                                                         all.exporter.otlp.endpoint = "http://[::1]:99/base/";
                                                         all.exporter.otlp.headers = "authorization=Basic%20abc==,x-a = b ,";
                                                         all.resource.attributes = "service.name=no,team=a%2Cb";
                                                         all.service.name = "yes";
                                                         all.propagators = "tracecontext, baggage ,b3";
                                                         all.bsp.max.queue.size = "100";
                                                         all.bsp.schedule.delay = "250";
                                                         all.traces.sampler = "traceidratio";
                                                     }),
                                                     {"0.25"}, {.follow_caller = false});
    CHECK(rich.host == "::1" && rich.port == "99" && rich.path == "/base/v1/traces" && rich.batch == 100 && rich.delay == 250ms && !rich.follows_caller);
    CHECK_EQ(rich.header_lines, "authorization: Basic abc==\r\nx-a: b\r\n");
    CHECK(rich.resource[0].second == "yes" && rich.resource[1].second == "a,b");
    CHECK_EQ(rich.left_out, "baggage, b3");
    CHECK(!rich.sampler.asks_the_caller && rich.sampler.below == std::uint64_t{1} << 61);
    CHECK_EQ(inner::plan_of(with([](all_settings& all) { all.exporter.otlp.traces.endpoint = "http://host/k?a=b"; }), {}, {}).path, "/k?a=b");
}
void a_wrong_setting_stops_the_start() {
    try {
        const program one("https://host");
        check::failed(__FILE__, __LINE__, "it started");
    } catch (const Error& failed) {
        CHECK(failed.report().find("JUMPER-TELEMETRY-0001") != std::string::npos);
        CHECK_EQ(failed.faults().size(), 1u); // Found before anything was built, so no constructor failed.
    }
    const Application checked(Config::of({{"otel.metrics.exporter", "none"}, {"otel.exporter.otlp.endpoint", "https://host"}}), starters::async, starters::telemetry);
    const std::vector<Fault> faults = checked.check();
    CHECK(faults.size() == 1 && faults.front().code.text() == "JUMPER-TELEMETRY-0001");
    // The value and the key below it, side by side in one source.
    fake::collector to;
    program one(to.address(), {{"otel.traces.sampler", "parentbased_traceidratio"}, {"otel.traces.sampler.arg", "0"}});
    one.telemetry().span("never", [] {});
    one.app.stop();
    CHECK_EQ(to.spans().size(), 0u);
    CHECK_EQ(dropped_in_all, 0u);
}

// ---- Spans of the program.

void spans_inside_spans() {
    fake::collector to;
    program one(to.address());
    Telemetry& telemetry = one.telemetry();
    const Trace outside = Context::current().trace();
    CHECK(!outside);
    const int got = telemetry.span("outer", [&] {
        const Trace outer = Context::current().trace();
        CHECK(outer && outer.flags == 1);
        Span::current().set("a.text", "x").set("a.whole", -3).set("a.real", 0.5).set("a.truth", true).set("a.large", ~0ull).set("a.text", "y");
        telemetry.span("inner", [&] {
            CHECK(Context::current().trace().trace_id == outer.trace_id && Context::current().trace().span_id != outer.span_id);
            std::this_thread::sleep_for(3ms);
        });
        CHECK(Context::current().trace() == outer);
        jumper::with(Context::current().with_identity(Identity{"ann"}), [] { Span::current().set("a.login", true); }); // As a middleware does.
        return 7;
    });
    CHECK_EQ(got, 7);
    CHECK(!Context::current().trace());
    Span::current().set("nobody", 1);
    CHECK_THROWS(Error, telemetry.span("known", [] { throw Error(sold_out, "nothing left of s3cret", {}); }));
    CHECK_THROWS(std::runtime_error, telemetry.span("unknown", [] { throw std::runtime_error("s3cret"); }));
    CHECK_THROWS(std::runtime_error, telemetry.span("own word", [] {
        Span::current().fail("in_doubt");
        Span::current().fail("out_of_stock");
        throw std::runtime_error("s3cret");
    }));
    try {
        telemetry.span("cancelled", [] { throw Cancelled{}; });
    } catch (const Cancelled&) {}

    const std::vector<fake::span> all = to.wait_for(6);
    CHECK_EQ(all.size(), 6u);
    const fake::span &outer = named(all, "outer"), &within = named(all, "inner");
    CHECK(outer.trace.size() == 32 && outer.id.size() == 16 && outer.parent.empty() && outer.kind == 1 && outer.flags == 1 && outer.status == 0);
    CHECK(within.trace == outer.trace && within.parent == outer.id);
    CHECK(within.ended - within.began >= 3000000 && outer.began <= within.began && outer.ended >= within.ended);
    CHECK(outer["a.text"] == "y" && outer["a.whole"] == "int -3" && outer["a.real"] == "double 0.500000" && outer["a.truth"] == "bool true");
    CHECK_EQ(outer["a.login"], "bool true");
    CHECK_EQ(outer["a.large"], "int 9223372036854775807");
    CHECK(named(all, "known")["error.type"] == "SHOP-0001" && named(all, "known").status == 2);
    CHECK(named(all, "unknown")["error.type"] == "_OTHER" && named(all, "own word")["error.type"] == "out_of_stock");
    CHECK(named(all, "cancelled").status == 0 && named(all, "cancelled")["error.type"] == "(absent)");
    CHECK(to.everything().find("s3cret") == std::string::npos);
    const auto who = to.resource();
    CHECK(who.at("service.name") == "the shop" && who.at("telemetry.sdk.name") == "jumpercable" && who.at("telemetry.sdk.language") == "cpp");
    CHECK(to.everything().find("https://opentelemetry.io/schemas/1.46.0") != std::string::npos);
    const std::string head = to.heads().front();
    CHECK(head.starts_with("POST /v1/traces HTTP/1.1\r\n") && head.find("content-type: application/x-protobuf\r\n") != std::string::npos);
    CHECK_EQ(to.fault, "");
}
void spans_around_tasks() {
    fake::collector to;
    program one(to.address());
    Telemetry& telemetry = one.telemetry();
    const auto step = [](Telemetry& with, int number) -> Task<> {
        co_await with.span("step", [](int which) -> Task<> {
            for (int turn = 0; turn < 20; ++turn) {
                co_await sleep_for(100us);
                Span::current().set("shop.step", which);
            }
        }(number));
    };
    one.loops().wait(telemetry.span("all steps", [](Telemetry& with_it, auto make) -> Task<> { co_await jumper::all(make(with_it, 1), make(with_it, 2), make(with_it, 3)); }(telemetry, step)));
    CHECK_THROWS(DeadlineExceeded, one.loops().wait(with_timeout(5ms, telemetry.span("too slow", sleep_for(1h)))));
    const std::vector<fake::span> all = to.wait_for(5);
    CHECK_EQ(all.size(), 5u);
    std::string steps;
    for (const fake::span& of : all)
        if (of.name == "step") {
            CHECK(of.parent == named(all, "all steps").id && of.trace == named(all, "all steps").trace);
            steps += of["shop.step"] + " ";
        }
    CHECK(steps.find("int 1") != std::string::npos && steps.find("int 2") != std::string::npos && steps.find("int 3") != std::string::npos);
    CHECK_EQ(named(all, "too slow").status, 0u); // It was cancelled.
}
// A span that ended is not changed by work that goes on under its context.
void a_span_that_has_ended() {
    fake::collector to;
    program one(to.address());
    Context kept;
    one.telemetry().span("short", [&] { kept = Context::current(); });
    jumper::with(kept, [&] {
        Span::current().set("too.late", 1);
        Span::current().fail("too_late");
        one.telemetry().span("child", [] {});
    });
    const std::vector<fake::span> all = to.wait_for(2);
    CHECK(named(all, "short")["too.late"] == "(absent)" && named(all, "short").status == 0);
    CHECK_EQ(named(all, "child").parent, named(all, "short").id);
    one.app.stop();
    jumper::with(kept, [&] { Span::current().set("after.the.stop", 1); });
}
void limits_of_a_span() {
    CHECK_EQ(inner::cut("abc", 3), "abc");
    CHECK_EQ(inner::cut("ab\xc3\xa9", 3), "ab"); // Never half a character.
    CHECK_EQ(inner::cut("a\xf0\x9f\x98\x80", 4), "a");
    CHECK_EQ(inner::cut("\x80\x80\x80\x80\x80\x80\x80\x80", 6).size(), 6u);
    fake::collector to;
    program one(to.address());
    one.telemetry().span("wide", [] {
        const auto here = Context::current().state()->span;
        static std::vector<std::string> names;
        for (int at = 0; at < 200; ++at) names.push_back("n" + std::to_string(at));
        for (const std::string& name : names) here->put(name, inner::attribute_value_of(1));
        here->put("n5", std::string_view("again"));
        here->put("n6", std::string(5000, 'x'));
        here->put("n7", std::string_view("\xff" "a\xc3"));
    });
    const std::vector<fake::span> all = to.wait_for(1);
    CHECK_EQ(all.at(0).facts.size(), 128u);
    CHECK_EQ(all.at(0).lost, 72u);
    CHECK_EQ(all.at(0)["n5"], "again");
    CHECK_EQ(all.at(0)["n6"].size(), 1024u);
    CHECK_EQ(all.at(0)["n7"], "\xef\xbf\xbd" "a\xef\xbf\xbd"); // A collector refuses a whole batch for a byte that is no UTF-8.
}
void without_a_starter_or_switched_off() {
    Telemetry& none = Telemetry::none();
    CHECK_EQ(none.span("nothing", [] { return Context::current().trace() ? 1 : 2; }), 2);
    CHECK_EQ(none.dropped_spans(), 0u);
    fake::collector to;
    for (const auto& [key, value] : std::vector<std::pair<std::string_view, std::string_view>>{{"otel.sdk.disabled", "true"}, {"otel.traces.exporter", "none"}, {"otel.traces.sampler", "always_off"}}) {
        program one(to.address(), {{key, value}});
        CHECK_EQ(one.get("/orders/1"), 200);
        one.telemetry().span("quiet", [] { Span::current().set("a", "b"); });
        one.app.stop();
        CHECK_EQ(dropped_in_all, 0u);
    }
    CHECK_EQ(to.asked.load(), 0);
}

// ---- Which traces.

void the_share_of_a_sampler() {
    const auto recorded = [](double share, bool parent_based, std::optional<unsigned char> callers) {
        inner::otel_settings all;
        all.metrics.exporter = "none";
        all.traces.sampler = parent_based ? "parentbased_traceidratio" : "traceidratio";
        inner::telemetry_state state(inner::plan_of(all, {std::to_string(share)}, {}));
        int count = 0;
        for (int turn = 0; turn < 10000; ++turn) {
            inner::context_state context;
            context.trace.trace_id.fill(static_cast<unsigned char>(turn % 251 + 1));
            context.trace.span_id.fill(1);
            context.trace.flags = callers.value_or(0);
            state.begin(context, "one", inner::span_kind::server, callers.has_value());
            count += context.trace.flags;
            CHECK_EQ(context.span != nullptr, context.trace.flags == 1);
            // Whatever runs inside does the same.
            state.begin(context, "two", inner::span_kind::internal, false);
            CHECK_EQ(context.span->is_sampled, context.trace.flags == 1);
        }
        return count;
    };
    CHECK_EQ(recorded(0, true, std::nullopt), 0);
    CHECK_EQ(recorded(1, true, std::nullopt), 10000);
    const int tenth = recorded(0.1, true, std::nullopt);
    CHECK(tenth > 850 && tenth < 1150); // Five times the deviation of 30.
    CHECK_EQ(recorded(0.1, true, 1), 10000);
    CHECK_EQ(recorded(1, true, 0), 0);
    CHECK_EQ(recorded(1, true, 2), 0); // Another flag than "sampled".
    const int by_id = recorded(0.5, false, 0); // By the id, whatever the caller says.
    CHECK(by_id > 4500 && by_id < 5500);
    // The last eight bytes of the id decide, as in the other languages. So two services with one share pick the same traces.
    inner::otel_settings half;
    half.metrics.exporter = "none";
    half.traces.sampler = "traceidratio";
    inner::telemetry_state state(inner::plan_of(half, {"0.5"}, {}));
    for (const auto& [first, last, wanted] : std::vector<std::tuple<unsigned char, unsigned char, int>>{{0xFF, 0x7F, 1}, {0xFF, 0x00, 1}, {0x00, 0x80, 0}, {0x00, 0xFF, 0}}) {
        inner::context_state context;
        context.trace.trace_id.fill(first);
        context.trace.trace_id[8] = last;
        context.trace.span_id.fill(1);
        state.begin(context, "one", inner::span_kind::server, true);
        CHECK_EQ(static_cast<int>(context.trace.flags), wanted);
    }
}
void the_trace_of_a_caller() {
    fake::collector to;
    program one(to.address(), {{"otel.traces.sampler", "parentbased_always_off"}});
    const std::string trace = "4bf92f3577b34da6a3ce929d0e0e4736", parent = "00f067aa0ba902b7";
    CHECK_EQ(one.get("/orders/1", "traceparent: 00-" + trace + "-" + parent + "-01\r\n"), 200);
    CHECK_EQ(one.get("/orders/2", "traceparent: 00-" + trace + "-" + parent + "-00\r\n"), 200);
    for (const std::string& wrong : std::vector<std::string>{"", "x", "00-" + trace + "-" + parent + "-1", "ff-" + trace + "-" + parent + "-01", "00-" + std::string(32, '0') + "-" + parent + "-01", "00-" + trace + "-" + std::string(16, '0') + "-01",
                                    "00-" + trace + "-" + parent + "-01-more", std::string(4000, 'a')})
        CHECK_EQ(one.get("/orders/3", "traceparent: " + wrong + "\r\n"), 200);
    CHECK_EQ(one.get("/orders/4", "traceparent: 00-" + trace + "-" + parent + "-01\r\ntraceparent: 00-" + trace + "-" + parent + "-01\r\n"), 200);
    one.app.stop();
    const std::vector<fake::span> all = to.spans();
    CHECK_EQ(all.size(), 2u);
    const fake::span &server = named(all, "GET /orders/{id}"), &own = named(all, "find order");
    CHECK(server.trace == trace && server.parent == parent && server.id != parent && server.kind == 2);
    CHECK(own.trace == trace && own.parent == server.id && own["shop.id"] == "1");

    fake::collector alone;
    program closed(alone.address(), {{"jumper.telemetry.follow-caller", "false"}});
    CHECK_EQ(closed.get("/orders/1", "traceparent: 00-" + trace + "-" + parent + "-00\r\n"), 200);
    closed.app.stop();
    CHECK_EQ(alone.spans().size(), 2u);
    for (const fake::span& of : alone.spans()) CHECK(of.trace != trace && of.parent != parent);
}

// ---- The span of a request.

void a_request() {
    fake::collector to;
    program one(to.address(), {{"server.request-timeout", "50ms"}});
    CHECK_EQ(one.get("/orders/a%20b?token=s3cret", "authorization: Bearer s3cret\r\nuser-agent: s3cret\r\n"), 200);
    CHECK_EQ(one.get("/orders/1", {}, "HEAD"), 200);
    CHECK_EQ(one.get("/wait/9"), 200);
    CHECK_EQ(one.get("/nothing"), 404);
    CHECK_EQ(one.get("/orders/1", {}, "BREW"), 405);
    CHECK_EQ(one.get("/fail"), 500);
    CHECK_EQ(one.get("/forever"), 503);
    raw_client bad(one.port());
    bad.send("no request\r\n\r\n");
    CHECK_EQ(bad.answer().status, 400); // Before any middleware: no span.
    {
        raw_client leaves(one.port());
        leaves.send("GET /forever HTTP/1.1\r\nhost: gone\r\n\r\n");
        std::this_thread::sleep_for(10ms);
        leaves.reset();
    }
    std::this_thread::sleep_for(50ms);
    one.app.stop();

    const std::vector<fake::span> all = to.spans();
    CHECK_EQ(all.size(), 12u);
    const fake::span& get = named(all, "GET /orders/{id}");
    CHECK(get.kind == 2 && get.parent.empty() && get.status == 0);
    CHECK(get["http.request.method"] == "GET" && get["url.path"] == "/orders/a%20b" && get["url.scheme"] == "http" && get["http.route"] == "/orders/{id}");
    CHECK(get["http.response.status_code"] == "int 200" && get["server.address"] == "shop.example" && get["server.port"] == "int 8443" && get["network.protocol.version"] == "1.1");
    CHECK_EQ(get.facts.size(), 8u);
    CHECK_EQ(named(all, "HEAD /orders/{id}")["http.request.method"], "HEAD");
    CHECK(named(all, "wait for it")["shop.id"] == "9" && named(all, "wait for it")["shop.blocked"] == "bool true");
    CHECK_EQ(named(all, "wait for it").parent, named(all, "GET /wait/{id}").id);
    CHECK(named(all, "GET")["http.response.status_code"] == "int 404" && named(all, "GET")["http.route"] == "(absent)" && named(all, "GET").status == 0);
    CHECK(named(all, "HTTP")["http.request.method"] == "_OTHER" && named(all, "HTTP")["http.response.status_code"] == "int 405");
    CHECK(named(all, "GET /fail")["error.type"] == "500" && named(all, "GET /fail").status == 2 && named(all, "fail")["error.type"] == "_OTHER");
    int late = 0, gone = 0;
    for (const fake::span& of : all) {
        if (of.name != "GET /forever") continue;
        CHECK_EQ(of["http.response.status_code"], "(absent)");
        if (of["server.address"] == "gone") gone += of.status == 0 && of["error.type"] == "(absent)";
        else late += of.status == 2 && of["error.type"] == "timeout";
    }
    CHECK(late == 1 && gone == 1);
    for (const char* const word : {"s3cret", "BREW", "secret of the program"}) CHECK(to.everything().find(word) == std::string::npos);
    for (const fake::span& of : all) CHECK(of["client.address"] == "(absent)" && of["url.query"] == "(absent)");
}
void a_request_that_a_stop_ends() {
    fake::collector to;
    program one(to.address(), {{"jumper.stop.timeout", "1200ms"}, {"server.request-timeout", "700ms"}});
    raw_client waits(one.port());
    waits.send("GET /forever HTTP/1.1\r\nhost: late\r\n\r\n");
    CHECK_EQ(waits.answer().status, 503);
    waits.send("GET /forever HTTP/1.1\r\nhost: stopped\r\n\r\n");
    std::this_thread::sleep_for(50ms);
    one.app.stop();
    const std::vector<fake::span> all = to.spans(); // The last send came after the server.
    CHECK_EQ(all.size(), 2u);
    for (const fake::span& of : all) CHECK_EQ(of["error.type"], of["server.address"] == "late" ? "timeout" : "stopped");
}

// ---- The collector.

void a_full_batch_leaves_at_once() {
    fake::collector to;
    program one(to.address(), {{"otel.bsp.schedule.delay", "1h"}, {"otel.bsp.max.export.batch.size", "10"}});
    for (int at = 0; at < 25; ++at) one.telemetry().span("one", [] {});
    CHECK_EQ(to.wait_for(20).size(), 20u);
    std::this_thread::sleep_for(30ms);
    CHECK_EQ(to.spans().size(), 20u); // Five wait for the delay.
    CHECK_EQ(to.asked.load(), 2);
    one.app.stop();
    CHECK_EQ(to.spans().size(), 25u); // And leave with the stop.
    CHECK_EQ(dropped_in_all, 0u);
}
// Sends requests and spans while the collector does what it does. None of them may feel it.
std::chrono::milliseconds slowest(program& one, int spans) {
    std::chrono::milliseconds worst{0};
    const auto time = [&worst](auto work) {
        const auto began = clock_::now();
        work();
        worst = std::max(worst, std::chrono::duration_cast<std::chrono::milliseconds>(clock_::now() - began));
    };
    for (int at = 0; at < spans; ++at) time([&] { one.telemetry().span("one", [] {}); });
    for (int at = 0; at < 20; ++at) time([&] { CHECK_EQ(one.get("/orders/1"), 200); });
    return worst;
}
void a_collector_that_never_answers() {
    fake::collector* here = nullptr;
    fake::collector to([&here](int) {
        here->hang();
        return std::string();
    });
    here = &to;
    program one(to.address(), {{"otel.bsp.max.queue.size", "100"}, {"otel.bsp.max.export.batch.size", "50"}});
    for (int at = 0; at < 50; ++at) one.telemetry().span("first", [] {});
    for (int turn = 0; turn < 1000 && to.asked == 0; ++turn) std::this_thread::sleep_for(1ms); // One batch is on its way.
    CHECK(slowest(one, 500) < 1000ms);
    CHECK_EQ(one.telemetry().dropped_spans(), 440u); // 500 of the program and 40 of the requests, and room for 100.
    const auto began = clock_::now();
    one.app.stop();
    const auto took = clock_::now() - began;
    CHECK(took > 1900ms && took < 2600ms); // The two seconds of the last send, and no more.
    CHECK_EQ(dropped_in_all, 590u);
}
void a_collector_that_is_gone() {
    int port = 0;
    { port = fake::collector{}.port; }
    program one("http://127.0.0.1:" + std::to_string(port), {{"otel.exporter.otlp.timeout", "100ms"}});
    CHECK(slowest(one, 50) < 1000ms);
    for (int turn = 0; turn < 4000 && one.telemetry().dropped_spans() < 90; ++turn) std::this_thread::sleep_for(1ms);
    CHECK_EQ(one.telemetry().dropped_spans(), 90u);
    const auto began = clock_::now();
    one.app.stop();
    CHECK(clock_::now() - began < 1500ms);
    {
        program patient("http://127.0.0.1:" + std::to_string(port), {{"otel.bsp.schedule.delay", "1h"}});
        patient.telemetry().span("one", [] {});
        const auto again = clock_::now();
        patient.app.stop();
        CHECK(clock_::now() - again < 200ms + (is_windows ? 2000ms : 0ms)); // It tries nothing twice. Windows itself knocks three times.
    }
    CHECK_EQ(dropped_in_all, 1u);
}
void a_name_that_nobody_knows() {
    program one("http://no-such-host.invalid:4318", {{"otel.exporter.otlp.timeout", "100ms"}});
    one.telemetry().span("one", [] {});
    std::this_thread::sleep_for(50ms);
    const auto began = clock_::now();
    one.app.stop();
    CHECK(clock_::now() - began < 2600ms); // Also when the name server takes its time.
    CHECK_EQ(dropped_in_all, 1u);
}
void a_collector_that_lies() {
    for (const std::string& says :
         std::vector<std::string>{"nonsense\r\n\r\n", "FTTP/1.1 200 x\r\n\r\n", "HTTP/1.1 99 x\r\n\r\n", "HTTP/1.1 2000 x\r\n\r\n", "SSH-2.0-x\r\n", std::string(100000, 'x'), std::string(500, '\0'), "HTTP/1.1 200",
                                  std::string(fake::collector::endless), fake::collector::status(400), fake::collector::status(500), fake::collector::status(302)}) {
        fake::collector to([&says](int) { return says; });
        program one(to.address());
        const auto began = clock_::now();
        one.telemetry().span("one", [] {});
        for (int turn = 0; turn < 2000 && one.telemetry().dropped_spans() < 1; ++turn) std::this_thread::sleep_for(1ms);
        CHECK_EQ(one.telemetry().dropped_spans(), 1u);
        check::that(to.asked == 1 && clock_::now() - began < 1500ms, ("sent once: " + says.substr(0, 20)).c_str(), __FILE__, __LINE__); // A new try follows few answers only.
        CHECK_EQ(one.get("/orders/1"), 200);
    }
}
// Each batch has its time. A slow one is given up, and the next one arrives.
void a_collector_that_is_slow() {
    fake::collector to([](int number) {
        if (number == 1) std::this_thread::sleep_for(400ms);
        return fake::collector::status(200);
    });
    program one(to.address(), {{"otel.exporter.otlp.timeout", "100ms"}});
    one.telemetry().span("late", [] {});
    for (int turn = 0; turn < 2000 && one.telemetry().dropped_spans() < 1; ++turn) std::this_thread::sleep_for(1ms);
    CHECK(to.asked == 1 && one.telemetry().dropped_spans() == 1);
    std::this_thread::sleep_for(400ms);
    one.telemetry().span("in time", [] {});
    static_cast<void>(named(to.wait_for(2), "in time"));
    CHECK_EQ(one.telemetry().dropped_spans(), 1u);
}
void several_batches_leave_with_the_stop() {
    fake::collector to([](int number) {
        if (number == 1) std::this_thread::sleep_for(100ms);
        return fake::collector::status(200);
    });
    program one(to.address(), {{"otel.bsp.schedule.delay", "1h"}, {"otel.bsp.max.export.batch.size", "10"}});
    for (int at = 0; at < 10; ++at) one.telemetry().span("one", [] {});
    for (int turn = 0; turn < 1000 && to.asked == 0; ++turn) std::this_thread::sleep_for(1ms);
    for (int at = 0; at < 25; ++at) one.telemetry().span("one", [] {});
    one.app.stop();
    CHECK_EQ(to.spans().size(), 35u);
    CHECK_EQ(to.asked.load(), 4);
    CHECK_EQ(dropped_in_all, 0u);
}
void a_new_try() {
    fake::collector to([](int number) { return number == 1 ? fake::collector::status(503) : number == 2 ? std::string() : fake::collector::status(200); });
    program one(to.address());
    one.telemetry().span("one", [] {});
    CHECK_EQ(to.wait_for(1).size(), 1u);
    CHECK_EQ(to.asked.load(), 3);
    CHECK_EQ(one.telemetry().dropped_spans(), 0u);
}
// The texts of waiting spans have a limit of their own.
void wide_spans_do_not_fill_the_memory() {
    inner::otel_settings all;
    all.metrics.exporter = "none";
    inner::telemetry_state state(inner::plan_of(all, {}, {}));
    static std::vector<std::string> names;
    for (int at = 0; at < 128; ++at) names.push_back("w" + std::to_string(at));
    const auto fill = [&state] {
        for (int turn = 0; turn < 200; ++turn) {
            inner::context_state context;
            state.begin(context, "wide", inner::span_kind::server, false);
            for (const std::string& name : names) context.span->put(name, std::string(1024, 'x'));
            state.end(context.span);
            state.end(context.span); // Twice counts once.
        }
    };
    fill();
    CHECK_EQ(state.waiting(), 64u); // Of 128 kB each, in 8 MB.
    CHECK_EQ(state.queue_full.load(), 136u);
    CHECK_EQ(state.take(10).size(), 10u);
    CHECK_EQ(state.waiting(), 54u);
    fill();
    CHECK_EQ(state.waiting(), 64u); // What has left makes room.
}
// A text that takes the place of another one is counted once.
void an_attribute_that_changes() {
    inner::otel_settings all;
    all.metrics.exporter = "none";
    inner::telemetry_state state(inner::plan_of(all, {}, {}));
    inner::context_state context;
    state.begin(context, "import", inner::span_kind::server, false);
    for (int at = 0; at < 9000; ++at) context.span->put("import.file", std::string(1000, 'x'));
    CHECK_EQ(context.span->bytes, 1000u);
    context.span->put("import.file", inner::attribute_value_of(1));
    CHECK_EQ(context.span->bytes, 0u);
    context.span->put("import.file", std::string_view("abc"));
    CHECK_EQ(context.span->bytes, 3u);
    state.end(context.span);
    CHECK_EQ(state.waiting(), 1u);
}
// One batch is lost, and counted. The next one arrives.
#ifndef JUMPER_TEST_CANNOT_REPLACE_NEW
void a_batch_for_which_no_memory_is_left() {
    fake::collector to;
    program one(to.address(), {{"otel.bsp.schedule.delay", "100ms"}});
    static std::vector<std::string> names;
    for (int at = 0; at < 100; ++at) names.push_back("m" + std::to_string(at));
    memory_ends_at = 1'000'000;
    for (int span = 0; span < 20; ++span)
        one.telemetry().span("wide", [] {
            for (const std::string& name : names) Context::current().state()->span->put(name, std::string(1024, 'x'));
        });
    for (int turn = 0; turn < 2000 && one.telemetry().dropped_spans() < 20; ++turn) std::this_thread::sleep_for(1ms);
    memory_ends_at = no_limit;
    CHECK_EQ(one.telemetry().dropped_spans(), 20u);
    one.telemetry().span("after", [] {});
    for (int turn = 0; turn < 2000 && to.asked == 0; ++turn) std::this_thread::sleep_for(1ms);
    CHECK_EQ(to.asked.load(), 1);
    one.app.stop();
    CHECK_EQ(dropped_in_all, 20u);
}
// No memory for the list of a batch. The spans wait, the exporter asks once in each delay, and then they arrive.
void a_batch_that_cannot_be_taken() {
    std::atomic<bool> goes_on = false;
    fake::collector to([&goes_on](int number) {
        has_memory = true; // The collector stands for another computer.
        while (number == 1 && !goes_on) std::this_thread::sleep_for(1ms);
        return fake::collector::status(200);
    });
    program one(to.address(), {{"otel.bsp.schedule.delay", "50ms"}, {"otel.bsp.max.export.batch.size", "1000"}, {"otel.bsp.max.queue.size", "4000"}});
    for (int at = 0; at < 1000; ++at) one.telemetry().span("one", [] {});
    for (int turn = 0; turn < 2000 && to.asked == 0; ++turn) std::this_thread::sleep_for(1ms); // The exporter waits for the answer.
    for (int at = 0; at < 2500; ++at) one.telemetry().span("one", [] {});
    refused_memory = 0;
    memory_ends_at = 1000 * sizeof(std::shared_ptr<int>);
    goes_on = true;
    std::this_thread::sleep_for(500ms);
    memory_ends_at = no_limit;
    CHECK(refused_memory >= 1 && refused_memory <= 11); // No loop that asks without a pause.
    CHECK_EQ(to.wait_for(3500).size(), 3500u);
    one.app.stop();
    CHECK_EQ(dropped_in_all, 0u);
}
#endif
void many_threads() {
    fake::collector to;
    program one(to.address(), {{"otel.bsp.max.queue.size", "100000"}, {"otel.bsp.schedule.delay", "1"}});
    {
        std::vector<std::jthread> all;
        for (int thread = 0; thread < 6; ++thread)
            all.emplace_back([&one] {
                for (int turn = 0; turn < 500; ++turn) one.telemetry().span("one", [&] { one.telemetry().span("two", [] { Span::current().set("a", 1); }); });
            });
    }
    one.app.stop();
    CHECK_EQ(to.spans().size(), 6000u);
    CHECK_EQ(dropped_in_all, 0u);
    std::map<std::string, int> ids;
    for (const fake::span& of : to.spans()) ++ids[of.id];
    CHECK_EQ(ids.size(), 6000u);
}

} // namespace

int main(int argc, char** argv) {
    return check::run(argc, argv,
                      {{"settings of all kinds", settings_of_all_kinds},
                       {"a wrong setting stops the start", a_wrong_setting_stops_the_start},
                       {"spans inside spans", spans_inside_spans},
                       {"spans around tasks", spans_around_tasks},
                       {"a span that has ended", a_span_that_has_ended},
                       {"limits of a span", limits_of_a_span},
                       {"without a starter or switched off", without_a_starter_or_switched_off},
                       {"the share of a sampler", the_share_of_a_sampler},
                       {"the trace of a caller", the_trace_of_a_caller},
                       {"a request", a_request},
                       {"a request that a stop ends", a_request_that_a_stop_ends},
                       {"a full batch leaves at once", a_full_batch_leaves_at_once},
                       {"a collector that never answers", a_collector_that_never_answers},
                       {"a collector that is gone", a_collector_that_is_gone},
                       {"a name that nobody knows", a_name_that_nobody_knows},
                       {"a collector that lies", a_collector_that_lies},
                       {"a collector that is slow", a_collector_that_is_slow},
                       {"several batches leave with the stop", several_batches_leave_with_the_stop},
                       {"a new try", a_new_try},
                       {"wide spans do not fill the memory", wide_spans_do_not_fill_the_memory},
                       {"an attribute that changes", an_attribute_that_changes},
#ifndef JUMPER_TEST_CANNOT_REPLACE_NEW
                       {"a batch for which no memory is left", a_batch_for_which_no_memory_is_left},
                       {"a batch that cannot be taken", a_batch_that_cannot_be_taken},
#endif
                       {"many threads", many_threads}});
}
