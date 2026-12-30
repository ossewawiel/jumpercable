#include "net/src/listener.hpp"
#include "net/src/stream.hpp"

#include "check.hpp"
#include "log/src/logs_state.hpp"
#include "raw_client.hpp"

#include <jumper/async/async.hpp>

#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace std::chrono_literals;
using jumper::Task;
namespace inner = jumper::detail;

namespace {

struct machine {
    inner::logs_state logs{[](std::string_view) {}, [](std::string_view) { return std::optional(jumper::Level::off); }};
    jumper::Logs logs_component{logs};
    inner::loops_state state{{.loops = 2, .blocking = {}, .plain = {}, .blocked_after = 10s}, logs_component};
    jumper::EventLoops loops{state};
    jumper::TaskScope work{loops};
    // Each connection gets a task of this function.
    std::shared_ptr<inner::listener> listens(std::function<Task<>(std::shared_ptr<inner::stream>)> serve, std::chrono::milliseconds often = 1h, int most = 1000) {
        auto one = std::make_shared<inner::listener>(
            state.pick(), logs_component.logger("net"), [this]() -> inner::loop& { return state.pick(); },
            [this, serve, often, most](inner::loop& home, asio::ip::tcp::socket socket) {
                inner::start_in(work, serve(std::make_shared<inner::stream>(home, std::move(socket), often)), home);
                return ++accepted < most;
            });
        one->open("127.0.0.1", 0);
        one->start();
        return one;
    }
    std::atomic<int> accepted = 0;
};
bool soon(const std::function<bool()>& holds) {
    for (int at = 0; at < 10000 && !holds(); ++at) std::this_thread::sleep_for(1ms);
    return holds();
}

// Sends back what comes, and holds no more than one buffer of it.
Task<> echo(std::shared_ptr<inner::stream> line) {
    for (;;) {
        const std::string text(line->arrived());
        line->take(text.size());
        for (std::size_t sent = 0; sent < text.size();) {
            sent += line->send_now(std::string_view(text).substr(sent));
            if (line->ended()) co_return line->close();
            if (sent == text.size()) break;
            line->want_room();
            co_await line->change();
        }
        if (line->ended()) co_return line->close();
        line->want();
        co_await line->change();
    }
}
void bytes_there_and_back() {
    machine m;
    const auto port = m.listens(echo);
    raw_client client(port->port());
    std::string large;
    for (int at = 0; large.size() < 200'000; ++at) large += std::to_string(at) + ",";
    std::jthread sends([&] { client.send("HTTP/1.1 200 x\r\ncontent-length: " + std::to_string(large.size()) + "\r\n\r\n" + large); });
    sends.join(); // The system holds what nobody reads yet, on both sides.
    CHECK(client.answer().body == large);
    client.end_sending();
    CHECK(client.closes());
    port->close();
    CHECK_THROWS(std::exception, raw_client(1));
}

void a_limit_ends_a_wait() {
    machine m;
    std::atomic<int> took = -1;
    const auto port = m.listens(
        [&took](std::shared_ptr<inner::stream> line) {
            return [](std::shared_ptr<inner::stream> of, std::atomic<int>* out) -> Task<> {
                of->limit(1h);
                of->limit(50ms); // A nearer limit counts at once.
                const auto began = std::chrono::steady_clock::now();
                while (!of->late() && !of->ended()) {
                    of->want();
                    co_await of->change();
                }
                *out = of->late() ? static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began).count()) : -2;
                of->close();
            }(std::move(line), &took);
        },
        1h);
    raw_client client(port->port());
    CHECK(client.closes(5s));
    CHECK(took >= 45 && took < 2000);
    port->close();
}

void a_pause_and_a_close() {
    machine m;
    const auto port = m.listens(echo, 1h, 1); // One connection, and then a pause.
    raw_client first(port->port()), second(port->port());
    second.send("x");
    CHECK(soon([&] { return m.accepted == 1; }));
    std::this_thread::sleep_for(50ms);
    CHECK_EQ(m.accepted.load(), 1);
    port->go_on();
    CHECK(soon([&] { return m.accepted == 2; }));
    first.reset();
    second.reset();
    const int number = port->port();
    port->close();
    CHECK_THROWS(std::exception, raw_client(number));
}

} // namespace

int main(int argc, char** argv) {
    return check::run(argc, argv, {{"bytes_there_and_back", bytes_there_and_back}, {"a_limit_ends_a_wait", a_limit_ends_a_wait}, {"a_pause_and_a_close", a_pause_and_a_close}});
}
