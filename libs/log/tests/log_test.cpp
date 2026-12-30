#include "base/src/text.hpp"
#include "check.hpp"
#include "log/src/logs_state.hpp"

#include <jumper/base/context.hpp>

#include <algorithm>
#include <chrono>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace std::chrono_literals;
using jumper::Level;
namespace inner = jumper::detail;

namespace {

struct kept {
    std::mutex mutex;
    std::string text;
    std::map<std::string, Level, std::less<>> levels;
    inner::logs_state logs{[this](std::string_view lines) {
                               const std::lock_guard lock(mutex);
                               text += lines;
                           },
                           [this](std::string_view name) -> std::optional<Level> {
                               const auto found = levels.find(name);
                               return found == levels.end() ? std::nullopt : std::optional(found->second);
                           }};
    std::string written() {
        CHECK(logs.writer.flush(5s));
        const std::lock_guard lock(mutex);
        return std::exchange(text, {});
    }
};
std::string after_time(const std::string& line) { return line.substr(line.find("\"level\"")); }

void a_line() {
    inner::name_this_thread("test");
    kept all;
    jumper::Logger& log = all.logs.logger("shop.Billing");
    log.info("billing {order} for {} in {time_taken}, {{done}} {ok}", 7, "an\"n", 250ms, true);
    CHECK_EQ(after_time(all.written()), "\"level\":\"info\",\"logger\":\"shop.Billing\",\"message\":\"billing 7 for an\\\"n in 250ms, {done} true\",\"thread\":\"test\","
                                        "\"order\":7,\"time_taken\":\"250ms\",\"ok\":true}\n");
    log.error("failed: {}", std::runtime_error("no"));
    CHECK_EQ(after_time(all.written()), "\"level\":\"error\",\"logger\":\"shop.Billing\",\"message\":\"failed: no\",\"thread\":\"test\"}\n");
    log.warn("{ratio}", 0.5);
    CHECK(all.written().find("\"ratio\":0.5}") != std::string::npos);
    log.debug("not written");
    CHECK_EQ(all.written(), "");
    jumper::Logger::none().error("nowhere");
}

void the_trace_of_the_work() {
    kept all;
    jumper::Trace trace;
    trace.trace_id.fill(0xAB);
    trace.span_id.fill(0x01);
    jumper::with(jumper::Context{}.with_trace(trace), [&] { all.logs.logger("a").info("x"); });
    CHECK(all.written().find("\"trace_id\":\"abababababababababababababababab\",\"span_id\":\"0101010101010101\"}") != std::string::npos);
}

void levels() {
    kept all;
    all.levels = {{"root", Level::warn}, {"shop", Level::debug}, {"shop.Quiet", Level::off}};
    CHECK(all.logs.logger("shop.Billing").enabled(Level::debug) && !all.logs.logger("shop.Billing").enabled(Level::trace));
    CHECK(!all.logs.logger("other").enabled(Level::info) && all.logs.logger("other").enabled(Level::warn));
    CHECK(!all.logs.logger("shop.Quiet").enabled(Level::error));
    CHECK(inner::read_level("WARN") == Level::warn && !inner::read_level("loud"));
}

void names() {
    CHECK_EQ(inner::logger_name("shop::Billing"), "shop.Billing");
    CHECK_EQ(inner::logger_name("shop::{anonymous}::Billing<shop::A, int>"), "shop.Billing");
    CHECK_EQ(inner::logger_name("(anonymous namespace)::Billing"), "Billing");
    CHECK_EQ(inner::logger_name("shop::`anonymous-namespace'::Billing"), "shop.Billing");
}

// An output that hangs costs lines and never time.
void an_output_that_hangs() {
    std::promise<void> release;
    std::shared_future<void> released = release.get_future().share();
    std::mutex mutex;
    std::string text;
    inner::logs_state logs{[&](std::string_view lines) {
                               released.wait();
                               const std::lock_guard lock(mutex);
                               text += lines;
                           },
                           [](std::string_view) { return std::optional<Level>{}; }};
    const std::string large(100000, 'x');
    const auto began = std::chrono::steady_clock::now();
    for (int at = 0; at < 50; ++at) logs.logger("a").info("{}", large);
    CHECK(std::chrono::steady_clock::now() - began < 2s);
    CHECK(!logs.writer.flush(10ms));
    release.set_value();
    CHECK(logs.writer.flush(10s));
    const std::lock_guard lock(mutex);
    CHECK(text.find("\"dropped\":") != std::string::npos);
    CHECK(text.size() < 3u << 20);
}

void many_threads() {
    kept all;
    {
        std::vector<std::jthread> threads;
        for (int at = 0; at < 8; ++at)
            threads.emplace_back([&all, at] {
                for (int line = 0; line < 200; ++line) all.logs.logger("t" + std::to_string(at % 3)).info("line {line}", line);
            });
    }
    const std::string text = all.written();
    CHECK_EQ(std::count(text.begin(), text.end(), '\n'), 1600);
}

} // namespace

int main(int argc, char** argv) {
    return check::run(argc, argv, {{"a_line", a_line}, {"the_trace_of_the_work", the_trace_of_the_work}, {"levels", levels}, {"names", names},
                                   {"an_output_that_hangs", an_output_that_hangs}, {"many_threads", many_threads}});
}
