// The loggers of one application, and the thread that writes their lines. For the library's own sources only.
#pragma once

#include <jumper/log/log.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

namespace jumper::detail {

// Takes whole lines and never waits for the output. A thread of its own writes them. When it cannot keep up, lines are
// dropped and counted, and the count is a line of its own once the output takes lines again.
class line_writer {
public:
    using output = std::function<void(std::string_view lines)>;
    explicit line_writer(output to);
    ~line_writer(); // Waits at most one second for the lines that are left.
    line_writer(const line_writer&) = delete;
    line_writer& operator=(const line_writer&) = delete;

    void write(std::string_view line) noexcept;
    bool flush(std::chrono::milliseconds limit) noexcept; // False when lines are left.

private:
    static constexpr std::size_t most_waiting = std::size_t{1} << 20;
    struct shared;
    std::shared_ptr<shared> shared_;
};

struct logger_state {
    std::string name;
    std::atomic<Level> level{Level::off};
    line_writer* to = nullptr;
};

struct logs_state {
    // `configured` gives the level that a setting has for exactly this name, or nothing.
    logs_state(line_writer::output to, std::function<std::optional<Level>(std::string_view name)> configured)
        : writer(std::move(to)), configured_level(std::move(configured)) {}
    Logger& logger(std::string_view name);

    line_writer writer;

private:
    struct entry {
        logger_state state;
        Logger logger{state};
    };
    std::function<std::optional<Level>(std::string_view name)> configured_level;
    std::mutex mutex_;
    std::map<std::string, std::unique_ptr<entry>, std::less<>> loggers_;
};

void write_to_standard_output(std::string_view lines);
std::optional<Level> read_level(std::string_view text) noexcept;
// `shop::Billing` logs as `shop.Billing`: without an unnamed namespace, and without the arguments of a template.
std::string logger_name(std::string_view type_name);

} // namespace jumper::detail
