#include "exporter.hpp"

#include "async/src/engine.hpp"
#include "base/src/ids.hpp"
#include "base/src/text.hpp"
#include "otlp.hpp"

#include <asio/connect.hpp>
#include <asio/ip/tcp.hpp>
#include <asio/write.hpp>

#include <algorithm>
#include <array>
#include <span>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace jumper::detail {
namespace {
using asio::ip::tcp;
constexpr std::size_t longest_status_line = 1024;
constexpr std::chrono::milliseconds reserve{100}, most_for_the_stop{2000}, first_pause{500};

// `getaddrinfo` cannot be cancelled, and it can take a minute when the name server is gone. So it gets a thread that nobody
// waits for, and a stop goes on without it. The thread touches only what it holds.
Completion<std::vector<tcp::endpoint>> look_up(const std::string& host, const std::string& port) {
    Completion<std::vector<tcp::endpoint>> found;
    asio::error_code none;
    if (const asio::ip::address number = asio::ip::make_address(host, none); !none) {
        found.complete({tcp::endpoint(number, static_cast<unsigned short>(read_whole(port)->size))});
        return found;
    }
    std::thread([found, host, port] {
        std::vector<tcp::endpoint> all;
        try {
            asio::io_context io;
            asio::error_code failed;
            for (const auto& one : tcp::resolver(io).resolve(host, port, failed)) all.push_back(one.endpoint());
        } catch (const std::exception&) { all.clear(); }
        found.complete(std::move(all));
    }).detach();
    return found;
}

// Closes the connection when the task ends or is cancelled. What the system still does with it then ends, and holds its own
// share of the socket and of the buffers.
struct closer {
    std::shared_ptr<tcp::socket> socket;
    ~closer() {
        asio::error_code ignored;
        socket->close(ignored);
    }
};

// `HTTP/1.1 200 OK`. 0: no status line of HTTP.
int read_status(std::string_view line) {
    if (line.size() < 12 || !line.starts_with("HTTP/1.") || !is_digit(line[7]) || line[8] != ' ' || (line.size() > 12 && line[12] != ' ' && line[12] != '\r')) return 0;
    int status = 0;
    for (const char digit : line.substr(9, 3)) {
        if (!is_digit(digit)) return 0;
        status = status * 10 + (digit - '0');
    }
    return status >= 100 ? status : 0;
}

} // namespace

span_exporter::span_exporter(telemetry_state& state, EventLoops& loops, Logs& logs) : state_(state), log_(logs.logger("jumper.telemetry")), work_(loops) {
    state_.on_full_batch = [this] { call(); };
}

void span_exporter::start() {
    const telemetry_plan& plan = state_.plan;
    if (!plan.left_out.empty()) log_.warn("otel.propagators: this version reads and sends tracecontext alone, and leaves out {names}", plan.left_out);
    if (!plan.records || !plan.sends) return;
    has_started_ = true;
    work_.start(run());
}

void span_exporter::call() {
    Completion<> called;
    {
        const std::lock_guard lock(mutex_);
        is_called_ = true;
        called = called_;
    }
    called.complete();
}
Completion<> span_exporter::next_call() {
    const std::lock_guard lock(mutex_);
    called_ = Completion<>{};
    if (std::exchange(is_called_, false)) called_.complete();
    return called_;
}

Task<> span_exporter::run() {
    const std::size_t batch = state_.plan.batch;
    for (bool stops = false, pauses = false; !stops;) {
        const Completion<> called = next_call();
        if (pauses) stops = co_await first(stopping_.wait(), sleep_for(state_.plan.delay)) == 0;
        else if (state_.waiting() < batch) {
            const std::size_t who = co_await first(stopping_.wait(), called.wait(), sleep_for(state_.plan.delay));
            if (who == 1) continue;
            stops = who == 0;
        }
        pauses = true; // Until a batch is taken: without memory for it the spans stay where they are.
        try {
            telemetry_state::batch spans = state_.take(batch);
            pauses = false;
            if (!spans.empty()) co_await send(std::move(spans));
        } catch (const std::exception& failed) { // Such as no memory for one large batch. `Cancelled` is none of these, and ends the task.
            if (std::exchange(was_down_, true)) continue;
            if (pauses) log_.warn("a batch of spans could not be taken, and waits {why}", failed.what());
            else log_.warn("a batch of spans could not be sent, and is dropped {why}", failed.what());
        }
    }
    const std::lock_guard lock(mutex_);
    is_over_ = true;
    over_.notify_all();
}

Task<> span_exporter::send(telemetry_state::batch spans) {
    const std::size_t count = spans.size();
    // Until the collector has them. A stop that ends this task at once counts them too, and so does an exception.
    struct on_its_way {
        span_exporter& of;
        std::size_t count;
        ~on_its_way() { (of.stops_ ? of.state_.stopped : of.state_.export_failed).fetch_add(count); }
    } unsent{*this, count};
    auto message = std::make_shared<std::string>();
    {
        const telemetry_plan& plan = state_.plan;
        const std::string body = write_spans(plan, spans);
        spans.clear();
        const bool is_v6 = plan.host.find(':') != std::string::npos;
        *message = "POST " + plan.path + " HTTP/1.1\r\nhost: " + (is_v6 ? "[" + plan.host + "]" : plan.host) + ":" + plan.port +
                   "\r\ncontent-type: application/x-protobuf\r\nconnection: close\r\nuser-agent: OTel-OTLP-Exporter-jumpercable\r\n" + plan.header_lines + "content-length: ";
        append_number(*message, std::uint64_t{body.size()});
        *message += "\r\n\r\n";
        *message += body;
    }

    const auto ends = clock::now() + state_.plan.timeout;
    outcome came;
    for (clock::duration pause = first_pause;; pause *= 2) {
        came = co_await attempt_in(ends - clock::now(), message);
        if (came.arrived() || !came.may_try_again) break;
        std::array<unsigned char, 8> random{}; // Not all programs at the same moment.
        make_id(random);
        // A stop that has begun tries nothing twice.
        const auto wait = pause / 2 + pause * random[0] / 512;
        if (clock::now() + wait >= ends || co_await first(stopping_.wait(), sleep_for(wait)) == 0) break;
    }
    unsent.count = 0;
    if (came.arrived()) {
        if (std::exchange(was_down_, false)) log_.info("the collector takes spans again {host} {port}", state_.plan.host, state_.plan.port);
        co_return;
    }
    (stops_ ? state_.stopped : state_.export_failed).fetch_add(count);
    if (!std::exchange(was_down_, true))
        log_.warn("spans do not reach the collector, and are dropped {host} {port} {why} {status}", state_.plan.host, state_.plan.port, came.why, came.status);
}

Task<span_exporter::outcome> span_exporter::attempt_in(std::chrono::nanoseconds limit, std::shared_ptr<const std::string> message) {
    try {
        co_return co_await with_timeout(limit, attempt(std::move(message)));
    } catch (const DeadlineExceeded&) {
        co_return outcome{0, "time", false};
    } catch (const std::system_error&) {} // No thread or no socket is left. The next batch finds one again.
    co_return outcome{0, "connection", true};
}

Task<span_exporter::outcome> span_exporter::attempt(std::shared_ptr<const std::string> message) {
    const outcome no_connection{0, "connection", true};
    const std::vector<tcp::endpoint> where = co_await look_up(state_.plan.host, state_.plan.port).wait();
    if (where.empty()) co_return no_connection;

    const auto socket = std::make_shared<tcp::socket>(this_loop()->io);
    const closer at_the_end{socket};
    Completion<bool> connected;
    asio::async_connect(*socket, where, [connected, socket](const asio::error_code& failed, const tcp::endpoint&) { connected.complete(!failed); });
    if (!co_await connected.wait()) co_return no_connection;
    Completion<bool> sent;
    asio::async_write(*socket, asio::buffer(*message), [sent, socket, message](const asio::error_code& failed, std::size_t) { sent.complete(!failed); });

    // The collector may answer and close before it has read everything, as with 413. So a failed write is no reason not to read.
    const bool all_sent = co_await sent.wait();
    const auto room = std::make_shared<std::array<char, longest_status_line>>();
    std::size_t size = 0;
    for (;;) {
        Completion<std::size_t> arrived; // 0: the end.
        socket->async_read_some(asio::buffer(room->data() + size, room->size() - size), [arrived, socket, room](const asio::error_code& failed, std::size_t count) { arrived.complete(failed ? 0 : count); });
        const std::size_t count = co_await arrived.wait();
        size += count;
        const std::string_view text(room->data(), size);
        const std::size_t end = text.find('\n');
        if (end != std::string_view::npos) {
            const int status = read_status(text.substr(0, end));
            const bool again = status == 408 || status == 429 || (status >= 502 && status <= 504);
            co_return outcome{status, "answer", again};
        }
        if (count == 0) co_return outcome{0, size == 0 || !all_sent ? "connection" : "answer", size == 0};
        if (size == room->size()) co_return outcome{0, "answer", false};
    }
}

void span_exporter::stop(std::chrono::milliseconds limit) {
    if (has_started_) {
        const clock::time_point ends = clock::now() + std::clamp(limit - reserve, std::chrono::milliseconds{0}, most_for_the_stop);
        stops_ = true;
        stopping_.complete();
        std::unique_lock lock(mutex_);
        over_.wait_until(lock, ends, [this] { return is_over_; });
    }
    work_.stop(); // What is still on its way is counted as it ends.
    state_.closed = true;
    state_.stopped += state_.take(state_.plan.queue).size();
    const std::uint64_t full = state_.queue_full, failed = state_.export_failed, stopped = state_.stopped;
    if (full + failed + stopped != 0)
        log_.warn("spans were dropped since the start {spans} {queue_full} {export_failed} {stopped}", full + failed + stopped, full, failed, stopped);
}

} // namespace jumper::detail
