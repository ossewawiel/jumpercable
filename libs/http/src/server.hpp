// The server: it accepts connections, reads requests, and sends the answers of its handler. For the library's own
// sources only.
#pragma once

#include "bodies.hpp"
#include "message.hpp"
#include "observer.hpp"
#include "reader.hpp"

#include "async/src/engine.hpp"
#include "base/src/context_state.hpp"
#include "net/src/listener.hpp"
#include "net/src/stream.hpp"

#include <jumper/base/clock.hpp>
#include <jumper/base/describe.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_set>
#include <vector>

namespace jumper::detail {

struct server_settings {
    int port = 8080;
    std::string address;
    int max_http_request_header_size = 8192;
    std::int64_t max_request_body_size = 1 << 20;
    std::int64_t max_total_request_body_size = 8 << 20;
    int max_json_nesting = 1000;
    int max_json_list_items = 10000;
    int max_connections = 8192;
    std::chrono::milliseconds header_timeout{10000}, body_timeout{30000}, request_timeout{30000}, idle_timeout{60000}, answer_timeout{60000};
};
constexpr auto describe(type<server_settings>) {
    constexpr auto time = at_least(std::chrono::milliseconds{1}); // No limit can be switched off (D-64).
    return fields(field<&server_settings::port>("The port. 0: a free one.", at_least(0), at_most(65535)),
                  field<&server_settings::address>("The address to listen on. Empty: every address."),
                  field<&server_settings::max_http_request_header_size>("The first line and the header lines of a request.", bytes, at_least(1), at_most(1 << 28)),
                  field<&server_settings::max_request_body_size>("The body of a request.", bytes, at_least(1), at_most(1 << 30)),
                  field<&server_settings::max_total_request_body_size>("The bodies of all requests at one moment, together.", bytes, at_least(1), at_most(std::int64_t{1} << 40)),
                  field<&server_settings::max_json_nesting>("How many lists and objects a JSON value may sit inside.", at_least(1)),
                  field<&server_settings::max_json_list_items>("How many items the lists of one JSON body may hold together.", at_least(1)),
                  field<&server_settings::max_connections>("Open connections. The next one waits.", at_least(1)),
                  field<&server_settings::header_timeout>("From the first byte of a request to the end of its header lines.", time),
                  field<&server_settings::body_timeout>("From the header lines to the last byte of the body.", time),
                  field<&server_settings::request_timeout>("From the last byte of a request to the answer of the application.", time),
                  field<&server_settings::idle_timeout>("A connection without a request.", time),
                  field<&server_settings::answer_timeout>("From the first byte of an answer to its last.", time));
}

// What stands behind the server: the router of jumper-web.
struct request_handler {
    virtual ~request_handler() = default;
    // Before the request runs: the name of the work, its trace, and what `answer` needs to know again.
    virtual void prepare(request_state& request, context_state& context) = 0;
    // It throws jumper::Cancelled and nothing else.
    virtual Task<Response> answer(Request request) = 0;
};

class connection;
// What belongs to one event loop. Only its thread touches it.
struct loop_share {
    explicit loop_share(loop& mine) : home(mine) {}
    loop& home;
    std::unordered_set<connection*> open;
    std::string date; // `Tue, 29 Dec 2026 10:15:30 GMT`, made once in each second.
    std::chrono::sys_seconds date_is_from{};
};

struct server_state {
    server_state(const server_settings& wanted, EventLoops& loops, request_handler& handler, All<request_observer> observers, Logs& logs, Clock& clock);
    void start();
    void stop(std::chrono::milliseconds limit);

    const server_settings settings;
    loops_state& engine;
    request_handler& handler;
    const All<request_observer> observers;
    Logger& log;
    Clock& clock;
    body_total bodies;      // L8
    refusal_lines refusals; // Of L8.
    std::chrono::milliseconds shortest; // Of the limits.
    std::atomic<int> port{0};
    std::atomic<bool> stopping{false};

    // How many connections are open. The accept loop pauses at the limit (L7).
    std::mutex mutex;
    std::condition_variable closed_one;
    int open = 0;
    bool paused = false;

private:
    bool accepted(loop& home, asio::ip::tcp::socket socket);
    void on_each_loop(void (*what)(connection& one));
    void wait_until_empty(std::chrono::steady_clock::time_point until);
    std::vector<std::shared_ptr<loop_share>> shares_;
    std::shared_ptr<listener> listener_;
    TaskScope connections_; // The last member: its tasks use the others.
};

// The parts of the web starter that belong to this module. It needs a `request_handler`.
void server_parts(StarterRegistry& starter);

} // namespace jumper::detail
