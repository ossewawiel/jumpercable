#include "http/src/server.hpp"

#include "check.hpp"
#include "raw_client.hpp"

#include <jumper/app/app.hpp>
#include <jumper/async/async.hpp>
#include <jumper/http/http.hpp>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <fcntl.h>
#ifdef _WIN32
#include <io.h>
#include <share.h>
#include <sys/stat.h>
#else
#include <unistd.h>
#endif

using namespace jumper;
using namespace std::chrono_literals;
namespace inner = jumper::detail;

namespace {

// Stands where the router of jumper-web stands.
struct fake_handler final : inner::request_handler {
    static inline std::atomic<int> began = 0, cancelled = 0;
    static inline std::atomic<bool> hold = false;
    explicit fake_handler(EventLoops& loops) : loops_(loops) {}
    void prepare(inner::request_state& request, inner::context_state& context) override { context.name = std::string(request.text(request.method)) + " " + request.path; }
    Task<Response> answer(Request request) override {
        ++began;
        const std::string path = request.path();
        try {
            if (path == "/slow") co_await sleep_for(1h);
            if (path == "/soon") co_await sleep_for(300ms);
            if (path == "/held") co_await blocking([] {
                while (hold) std::this_thread::sleep_for(1ms);
            });
        } catch (const Cancelled&) {
            ++cancelled;
            throw;
        }
        if (path == "/late") { // Goes on in spite of the request to end, and still gives an answer.
            try {
                co_await sleep_for(1h);
            } catch (const Cancelled&) { ++cancelled; }
            co_return Response{200};
        }
        if (path == "/held_late") {
            try {
                co_await blocking([] { std::this_thread::sleep_for(800ms); }); // Nothing interrupts it.
            } catch (const Cancelled&) {}
            co_return Response{200};
        }
        if (path == "/big") co_return Response{200}.with_body(std::string(30'000'000, 'x'), "text/plain");
        if (path == "/204") co_return Response{204}.with_body("never sent", "text/plain");
        if (path == "/205") co_return Response{205}.with_body("never sent", "text/plain");
        if (path == "/problem") co_return inner::problem_answer(409, "the order is closed");
        const auto left = Context::current().time_left();
        co_return Response{200}.with_header("x-name", Context::current().name()).with_header("x-left", std::to_string(left.value_or(0ms).count())).with_body(path + request.body(), "text/plain");
    }
    EventLoops& loops_;
};
constexpr Starter server_only{"web", [](StarterRegistry& starter) {
                                  inner::server_parts(starter);
                                  starter.add<fake_handler>(deps<EventLoops>{}).as<inner::request_handler>();
                              }};

using settings = std::initializer_list<std::pair<std::string_view, std::string_view>>;
struct program {
    explicit program(settings more = {}) : app(Config::of({{"logging.level.root", "off"}, {"server.port", "0"}, {"jumper.async.loops", "2"}}).with(more), starters::async, server_only) {
        fake_handler::began = fake_handler::cancelled = 0;
        app.start();
        port = app.component<HttpServer>().port();
    }
    Application app;
    int port = 0;
};
bool soon(const std::function<bool()>& holds) {
    for (int at = 0; at < 10000 && !holds(); ++at) std::this_thread::sleep_for(1ms);
    return holds();
}
std::chrono::nanoseconds since(std::chrono::steady_clock::time_point began) { return std::chrono::steady_clock::now() - began; }
std::string get(std::string_view path, std::string_view lines = {}) { return "GET " + std::string(path) + " HTTP/1.1\r\nhost: a\r\n" + std::string(lines) + "\r\n"; }

#ifdef _WIN32
int copy_of_file(int file) { return _dup(file); }
void put_in_place(int from, int to) { _dup2(from, to), _close(from); }
int new_file(const char* name) {
    int file = -1;
    _sopen_s(&file, name, _O_CREAT | _O_TRUNC | _O_WRONLY | _O_BINARY, _SH_DENYNO, _S_IREAD | _S_IWRITE);
    return file;
}
#else
int copy_of_file(int file) { return dup(file); }
void put_in_place(int from, int to) { dup2(from, to), close(from); }
int new_file(const char* name) { return open(name, O_CREAT | O_TRUNC | O_WRONLY, 0600); }
#endif
// What the process writes to its standard output meanwhile: the log.
struct written_lines {
    written_lines() {
        std::fflush(stdout);
        before = copy_of_file(1);
        put_in_place(new_file(name), 1);
    }
    ~written_lines() { static_cast<void>(end()); }
    std::string end() {
        if (before < 0) return {};
        std::fflush(stdout);
        put_in_place(std::exchange(before, -1), 1);
        std::string text;
        {
            std::ifstream in(name, std::ios::binary);
            text.assign(std::istreambuf_iterator<char>(in), {});
        }
        std::filesystem::remove(name);
        return text;
    }
    const char* name = "server-test.log";
    int before = -1;
};

void answers() {
    program one;
    CHECK(one.port > 0);
    raw_client client(one.port);
    client.send(get("/a"));
    const raw_answer first = client.answer();
    CHECK_EQ(first.status, 200);
    CHECK_EQ(first.body, "/a");
    CHECK_EQ(first.header("x-name"), "GET /a");
    CHECK(std::stoi(first.header("x-left")) > 29000);
    CHECK_EQ(first.header("date").size(), 29u);
    CHECK_EQ(first.header("connection"), "");
    // Several requests at once, and one in small pieces, all on one connection.
    client.send(get("/soon") + "POST /b HTTP/1.1\r\nhost: a\r\ncontent-length: 3\r\n\r\nxyz\r\n" + get("/c"));
    CHECK_EQ(client.answer().body, "/soon");
    CHECK_EQ(client.answer().body, "/bxyz");
    CHECK_EQ(client.answer().body, "/c");
    for (const char letter : get("/pieces")) client.send(std::string_view(&letter, 1));
    CHECK_EQ(client.answer().body, "/pieces");
    client.send("HEAD /head HTTP/1.1\r\nhost: a\r\n\r\n");
    CHECK_EQ(client.answer(10s, false).header("content-length"), "5");
    client.send(get("/204") + get("/205"));
    const raw_answer nothing = client.answer(), empty = client.answer();
    CHECK(nothing.status == 204 && nothing.header("content-length").empty());
    CHECK(empty.status == 205 && empty.header("content-length") == "0");
    client.send("POST /ask HTTP/1.1\r\nhost: a\r\nexpect: 100-continue\r\ncontent-length: 2\r\n\r\n");
    CHECK_EQ(client.answer().status, 100);
    client.send("ok");
    CHECK_EQ(client.answer().body, "/askok");
    client.send(get("/big"));
    CHECK_EQ(client.answer().body.size(), 30'000'000u);
    client.send(get("/problem"));
    CHECK_EQ(client.answer().body, "{\"title\":\"Conflict\",\"status\":409,\"detail\":\"the order is closed\",\"instance\":\"/problem\"}");
    client.send(get("/last", "connection: close\r\n") + get("/never"));
    CHECK_EQ(client.answer().header("connection"), "close");
    client.end_sending();
    CHECK(client.closes(1s));
    CHECK_EQ(client.left(), "");
}

void refusals() {
    program one({{"server.max-request-body-size", "10B"}});
    const int before = fake_handler::began;
    raw_client client(one.port);
    client.send("GET /a;b HTTP/1.1\r\nhost: a\r\n\r\n" + get("/never"));
    const raw_answer bad = client.answer();
    CHECK_EQ(bad.status, 400);
    CHECK_EQ(bad.header("content-type"), "application/problem+json");
    CHECK_EQ(bad.header("connection"), "close");
    CHECK_EQ(bad.body, "{\"title\":\"Bad Request\",\"status\":400,\"detail\":\"The target of the request is not allowed.\"}");
    client.end_sending();
    CHECK(client.closes(1s));
    CHECK_EQ(client.left(), "");
    // A refusal of a HEAD request has no body either, also when its path is the reason.
    for (const std::string& asks : {std::string("HEAD /x HTTP/1.1\r\nhost: a\r\ncontent-length: 5000000\r\n\r\n"), std::string("HEAD /a;b HTTP/1.1\r\nhost: a\r\n\r\n"),
                                    "HEAD /" + std::string(9000, 'x'), std::string("HEAD /x HTTP/1.1\nhost: a\n\n"), std::string("\r\nHEAD /x HTTP/1.1\n"), std::string("HEAD /x\r\n"),
                                    std::string("HEAD  /x HTTP/1.1\r\n"), std::string("HEAD /x HTTP/3.0\r\n")}) {
        raw_client head(one.port);
        head.send(asks);
        const raw_answer no_body = head.answer(10s, false);
        CHECK(no_body.status >= 400 && no_body.header("content-length") != "0");
        CHECK(head.closes(5s));
        CHECK_EQ(head.left(), "");
    }
    // The refusal arrives, although the client sends on.
    raw_client large(one.port);
    large.send("POST /x?q HTTP/1.1\r\nhost: a\r\ncontent-length: 5000000\r\n\r\n" + std::string(1'000'000, 'x'));
    const raw_answer refused = large.answer();
    CHECK_EQ(refused.status, 413);
    CHECK(refused.body.find("\"instance\":\"/x\"") != std::string::npos);
    CHECK(large.closes(5s)); // Two seconds after the refusal, although this side stays open.
    // For a while the server takes what still arrives. A close at once would reset the connection, and a slow client would lose the answer.
    raw_client slow(one.port);
    slow.send("GET /a;b HTTP/1.1\r\nhost: a\r\n\r\n");
    for (int at = 0; at < 3; ++at) {
        std::this_thread::sleep_for(100ms);
        CHECK(slow.send("more"));
    }
    CHECK_EQ(slow.answer().status, 400);
    CHECK_EQ(fake_handler::began.load(), before);
}

void time_limits() {
    program one({{"server.header-timeout", "200ms"}, {"server.body-timeout", "300ms"}, {"server.idle-timeout", "400ms"}, {"server.request-timeout", "250ms"}, {"server.answer-timeout", "300ms"}});
    const auto began = std::chrono::steady_clock::now();
    raw_client idle(one.port), half(one.port), body(one.port), work(one.port), late(one.port), slow(one.port, 4096);
    half.send("GET / HT");
    body.send("POST /b HTTP/1.1\r\nhost: a\r\ncontent-length: 5\r\n\r\nxy");
    work.send(get("/slow"));
    late.send(get("/late"));
    slow.send(get("/big"));
    CHECK_EQ(half.answer().status, 408);
    CHECK(since(began) >= 200ms);
    const raw_answer no_body = body.answer();
    CHECK(no_body.status == 408 && no_body.body.find("\"instance\":\"/b\"") != std::string::npos);
    const raw_answer over = work.answer();
    CHECK(over.status == 503 && over.header("connection").empty());
    CHECK_EQ(late.answer().status, 200); // An answer that still comes is sent.
    CHECK(idle.closes(5s));
    CHECK(since(began) >= 400ms);
    std::this_thread::sleep_for(500ms);
    CHECK(slow.answer().body.size() < 30'000'000);
}
void after_a_time_limit() {
    written_lines lines;
    bool goes_on = false, still_answers = false;
    {
        program one({{"logging.level.root", "warn"}, {"server.request-timeout", "250ms"}});
        raw_client work(one.port), late(one.port);
        work.send(get("/slow"));
        late.send(get("/held_late"));
        goes_on = work.answer().status == 503 && work.send(get("/after")) && work.answer().status == 200; // On the same connection.
        late.send("\r\n"); // Something arrives after the limit. It is no second reason to warn.
        still_answers = late.answer().status == 200;
    }
    const std::string said = lines.end();
    CHECK(goes_on && still_answers);
    std::size_t warnings = 0;
    for (std::size_t at = 0; (at = said.find("took longer than", at)) != std::string::npos; ++at) ++warnings;
    CHECK_EQ(warnings, 2u); // One for each request.
}

void a_client_that_is_gone() {
    program one;
    raw_client polite(one.port), rude(one.port), stray(one.port);
    polite.send(get("/slow"));
    rude.send(get("/slow"));
    stray.send(get("/slow") + "\r\n"); // An empty line cannot hide that the client left.
    CHECK(soon([] { return fake_handler::began == 3; }));
    polite.end_sending();
    rude.reset();
    stray.end_sending();
    CHECK(soon([] { return fake_handler::cancelled == 3; }));
    CHECK(polite.closes(5s));
    CHECK_EQ(polite.left(), "");
    // Nor when it comes later, in one piece or in two.
    raw_client line(one.port), halves(one.port);
    line.send(get("/slow"));
    halves.send(get("/slow"));
    CHECK(soon([] { return fake_handler::began == 5; }));
    std::this_thread::sleep_for(50ms);
    line.send("\r\n");
    halves.send("\r");
    std::this_thread::sleep_for(50ms);
    halves.send("\n");
    std::this_thread::sleep_for(50ms);
    line.end_sending();
    halves.end_sending();
    const auto left = std::chrono::steady_clock::now();
    CHECK(soon([&] { return fake_handler::cancelled == 5 || since(left) > 5s; }) && since(left) < 5s);
}

void one_connection_too_many() {
    program one({{"server.max-connections", "2"}});
    auto first = std::make_unique<raw_client>(one.port);
    raw_client second(one.port);
    first->send(get("/1"));
    second.send(get("/2"));
    CHECK(first->answer().status == 200 && second.answer().status == 200);
    raw_client third(one.port);
    third.send(get("/3"));
    CHECK_EQ(third.answer(200ms).status, 0);
    first.reset();
    CHECK_EQ(third.answer().status, 200);
}

void a_stop_with_every_kind_of_connection() {
    program one({{"jumper.stop.timeout", "3s"}});
    fake_handler::hold = true;
    raw_client idle(one.port), half(one.port), soon_done(one.port), slow(one.port), reads_slowly(one.port, 4096), kept(one.port);
    kept.send(get("/first"));
    CHECK_EQ(kept.answer().status, 200);
    half.send("GET / HTTP/1.1\r\nhost");
    soon_done.send(get("/soon"));
    slow.send(get("/slow"));
    reads_slowly.send(get("/big"));
    CHECK(soon([] { return fake_handler::began == 4; }));
    std::this_thread::sleep_for(50ms);
    const auto began = std::chrono::steady_clock::now();
    std::jthread stops([&one] { one.app.stop(); });
    CHECK(idle.closes(500ms) && half.closes(500ms) && kept.closes(500ms));
    CHECK(half.left().empty());
    const raw_answer done = soon_done.answer();
    CHECK(done.status == 200 && done.header("connection") == "close");
    CHECK_EQ(slow.answer().status, 503); // Cancelled one second before the end.
    CHECK(since(began) >= 1900ms);
    stops.join();
    CHECK(since(began) < 3s);
    CHECK(reads_slowly.answer().body.size() < 30'000'000);
    CHECK_THROWS(std::exception, raw_client(one.port));
}

void a_handler_that_nothing_can_interrupt() {
    fake_handler::hold = true;
    program one({{"jumper.stop.timeout", "1200ms"}});
    raw_client client(one.port);
    client.send(get("/held"));
    CHECK(soon([] { return fake_handler::began == 1; }));
    const auto began = std::chrono::steady_clock::now();
    const auto outcome = CHECK_THROWS(Error, one.app.stop());
    CHECK(outcome->code() == codes::stop_incomplete && since(began) < 3s);
    CHECK_EQ(client.answer(1s).status, 0);
    fake_handler::hold = false;
    std::this_thread::sleep_for(200ms); // The stuck stop function returns now.
}

void a_port_that_is_taken() {
    program one;
    Application second(Config::of({{"logging.level.root", "off"}, {"server.port", std::to_string(one.port)}}), starters::async, server_only);
    const auto failed = CHECK_THROWS(StartupFailed, second.start());
    CHECK(failed->faults().size() == 2 && failed->faults()[1].code == codes::cannot_listen);
    Application none(Config::of({{"logging.level.root", "off"}, {"server.port", "0"}, {"server.idle-timeout", "0s"}, {"server.trusted-proxies", "10.0.0.0/8"}}), starters::async, server_only);
    CHECK_EQ(none.check().size(), 2u); // No limit can be switched off. And what the slice cannot do is no known setting.
}

// Many connections that come, ask, and leave at any moment, while the server stops. The sanitizers look at it.
void a_stop_under_load() {
    for (int round = 0; round < 5; ++round) {
        program one({{"jumper.stop.timeout", "5s"}});
        std::atomic<int> good = 0, wrong = 0;
        std::atomic<bool> ends = false;
        std::vector<std::jthread> clients;
        for (int at = 0; at < 8; ++at) {
            clients.emplace_back([&, at] {
                for (int count = 0; !ends; ++count) {
                    try {
                        raw_client client(one.port);
                        for (int request = 0; request < 20 && !ends; ++request) {
                            const std::string path = "/" + std::to_string(at) + "/" + std::to_string(request);
                            if (!client.send(get(count % 7 == 3 ? "/soon" : path))) break;
                            if (count % 7 == 3) break; // Leaves without its answer.
                            const raw_answer answer = client.answer(5s);
                            if (answer.status == 0) break; // The server closed the connection.
                            ++(answer.status == 200 && answer.body == path ? good : wrong);
                            if (answer.header("connection") == "close") break;
                        }
                    } catch (const std::exception&) { std::this_thread::sleep_for(1ms); } // The port is closed.
                }
            });
        }
        CHECK(soon([&] { return good > 300; }));
        one.app.stop();
        ends = true;
        clients.clear();
        CHECK_EQ(wrong.load(), 0);
    }
}

} // namespace

int main(int argc, char** argv) {
    return check::run(argc, argv,
                      {{"answers", answers}, {"refusals", refusals}, {"time_limits", time_limits}, {"after_a_time_limit", after_a_time_limit}, {"a_client_that_is_gone", a_client_that_is_gone},
                       {"one_connection_too_many", one_connection_too_many}, {"a_stop_with_every_kind_of_connection", a_stop_with_every_kind_of_connection},
                       {"a_handler_that_nothing_can_interrupt", a_handler_that_nothing_can_interrupt}, {"a_port_that_is_taken", a_port_that_is_taken},
                       {"a_stop_under_load", a_stop_under_load}});
}
