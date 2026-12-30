#include "logs_state.hpp"

#include "base/src/context_state.hpp"
#include "base/src/text.hpp"

#include <array>
#include <cstdio>
#include <span>
#include <thread>
#include <utility>

#if defined(_WIN32)
#include <io.h>
#else
#include <cerrno>
#include <unistd.h>
#endif

namespace jumper {
namespace detail {
namespace {

constexpr std::array<std::string_view, 6> level_names = {"trace", "debug", "info", "warn", "error", "off"};

void append_hex(std::string& out, std::span<const unsigned char> bytes) {
    static constexpr char digits[] = "0123456789abcdef";
    for (const unsigned char byte : bytes) {
        out += digits[byte >> 4];
        out += digits[byte & 15];
    }
}
void append_head(std::string& out, Level level, std::string_view logger) {
    out += "{\"time\":\"";
    append_time(out, std::chrono::system_clock::now());
    out += "\",\"level\":\"";
    out += level_names[static_cast<std::size_t>(level)];
    out += "\",\"logger\":";
    append_json_text(out, logger);
    out += ",\"message\":";
}

// A value as it stands in the message.
void append_plain(std::string& out, const log_value& value) {
    using kind = log_value::value_kind;
    switch (value.kind) {
    case kind::none: break;
    case kind::whole: append_number(out, std::int64_t{value.whole}); break;
    case kind::natural: append_number(out, std::uint64_t{value.natural}); break;
    case kind::real:
        if (!append_number(out, value.real)) out += value.real != value.real ? "nan" : value.real > 0 ? "inf" : "-inf";
        break;
    case kind::truth: out += value.natural != 0 ? "true" : "false"; break;
    case kind::text: out += value.text; break;
    case kind::time: out += duration_text(std::chrono::nanoseconds{value.whole}); break;
    }
}
// A value as a field of its own.
void append_field(std::string& out, const log_value& value) {
    using kind = log_value::value_kind;
    const bool is_number = value.kind == kind::whole || value.kind == kind::natural || value.kind == kind::truth;
    if (is_number) return append_plain(out, value);
    if (value.kind == kind::real && append_number(out, value.real)) return;
    std::string text;
    append_plain(text, value);
    append_json_text(out, text);
}

} // namespace

struct line_writer::shared {
    output to;
    std::mutex mutex;
    std::condition_variable changed;
    std::string waiting;
    std::uint64_t dropped = 0;
    bool writing = false, closing = false, ended = false, started = false;
    std::thread thread;

    void run() {
        name_this_thread("log");
        std::string now;
        std::unique_lock lock(mutex);
        for (;;) {
            changed.wait(lock, [this] { return closing || !waiting.empty() || dropped != 0; });
            if (waiting.empty() && dropped == 0) break;
            now.clear();
            now.swap(waiting);
            const std::uint64_t lost = std::exchange(dropped, 0);
            writing = true;
            lock.unlock();
            try {
                if (lost != 0) {
                    append_head(now, Level::warn, "jumper.log");
                    now += "\"the output did not keep up, and lines were dropped\",\"dropped\":";
                    append_number(now, lost);
                    now += "}\n";
                }
                to(now);
            } catch (...) { static_cast<void>(0); } // An output that is gone takes nothing, and there is nobody to tell.
            if (now.capacity() > 65536) now = std::string{};
            lock.lock();
            writing = false;
            changed.notify_all();
        }
        ended = true;
        changed.notify_all();
    }
};

line_writer::line_writer(output to) : shared_(std::make_shared<shared>()) { shared_->to = std::move(to); }

line_writer::~line_writer() {
    std::thread thread;
    bool has_ended = true;
    {
        std::unique_lock lock(shared_->mutex);
        shared_->closing = true;
        shared_->changed.notify_all();
        if (shared_->started) has_ended = shared_->changed.wait_for(lock, std::chrono::seconds{1}, [this] { return shared_->ended; });
        thread = std::move(shared_->thread);
    }
    if (!thread.joinable()) return;
    if (has_ended) thread.join();
    else thread.detach(); // It hangs in the output. It holds its own part of the state.
}

void line_writer::write(std::string_view line) noexcept {
    try {
        const std::lock_guard lock(shared_->mutex);
        if (shared_->closing) return;
        if (shared_->waiting.size() + line.size() > most_waiting) {
            ++shared_->dropped;
            return;
        }
        shared_->waiting += line;
        if (!shared_->started) {
            shared_->thread = std::thread([mine = shared_] { mine->run(); });
            shared_->started = true;
        }
        shared_->changed.notify_all();
    } catch (...) { static_cast<void>(0); } // Out of memory, or no thread: a log call never throws.
}

bool line_writer::flush(std::chrono::milliseconds limit) noexcept {
    std::unique_lock lock(shared_->mutex);
    if (!shared_->started) return true;
    return shared_->changed.wait_for(lock, limit, [this] { return shared_->waiting.empty() && shared_->dropped == 0 && !shared_->writing; });
}

void write_to_standard_output(std::string_view lines) {
#if defined(_WIN32)
    while (!lines.empty()) {
        const int written = _write(1, lines.data(), static_cast<unsigned>(lines.size()));
        if (written <= 0) return;
        lines.remove_prefix(static_cast<std::size_t>(written));
    }
#else
    while (!lines.empty()) {
        const ssize_t written = ::write(1, lines.data(), lines.size());
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) return;
        lines.remove_prefix(static_cast<std::size_t>(written));
    }
#endif
}

std::optional<Level> read_level(std::string_view text) noexcept {
    for (std::size_t at = 0; at < level_names.size(); ++at)
        if (same_but_for_case(text, level_names[at])) return static_cast<Level>(at);
    return std::nullopt;
}

std::string logger_name(std::string_view type_name) {
    std::string out;
    int depth = 0;
    std::string part;
    const auto end_part = [&] {
        // GCC, Clang and Visual Studio each write an unnamed namespace in a way of their own.
        const bool unnamed = part.empty() || part.find("anonymous") != std::string::npos || part.find("unnamed") != std::string::npos;
        if (!unnamed) out += (out.empty() ? "" : ".") + part;
        part.clear();
    };
    for (std::size_t at = 0; at < type_name.size(); ++at) {
        const char letter = type_name[at];
        if (letter == '>') --depth;
        if (letter == '<') ++depth;
        else if (letter == '>' || depth != 0) continue;
        else if (letter == ':' && at + 1 < type_name.size() && type_name[at + 1] == ':') end_part(), ++at;
        else part += letter;
    }
    end_part();
    return out;
}

Logger& logs_state::logger(std::string_view name) {
    const std::lock_guard lock(mutex_);
    if (const auto found = loggers_.find(name); found != loggers_.end()) return found->second->logger;
    auto made = std::make_unique<entry>();
    made->state.name = name;
    made->state.to = &writer;
    std::optional<Level> level;
    for (std::string_view one = name; !level;) { // The nearest name that has a level: shop.Billing, shop, root.
        level = configured_level(one);
        if (level || one == "root") break;
        const std::size_t dot = one.rfind('.');
        one = dot == std::string_view::npos ? std::string_view("root") : one.substr(0, dot);
    }
    made->state.level = level.value_or(Level::info);
    return loggers_.emplace(std::string(name), std::move(made)).first->second->logger;
}

} // namespace detail

bool Logger::enabled(Level level) const noexcept {
    return level != Level::off && level >= state_->level.load(std::memory_order_relaxed);
}

Logger& Logger::none() noexcept {
    static detail::logger_state silent;
    static Logger none{silent};
    return none;
}

void Logger::write_line(Level level, std::string_view message, const detail::log_value* values, std::size_t count) const noexcept {
    try {
        std::string text, fields;
        std::size_t next = 0;
        for (std::size_t at = 0; at < message.size(); ++at) {
            const char letter = message[at];
            const bool doubled = at + 1 < message.size() && message[at + 1] == letter;
            if ((letter == '{' || letter == '}') && doubled) {
                text += letter;
                ++at;
            } else if (letter == '{' && next < count) {
                const std::size_t close = message.find('}', at);
                const std::string_view name = message.substr(at + 1, close - at - 1);
                detail::append_plain(text, values[next]);
                if (!name.empty()) {
                    fields += ',';
                    detail::append_json_text(fields, name);
                    fields += ':';
                    detail::append_field(fields, values[next]);
                }
                ++next;
                at = close;
            } else text += letter;
        }
        std::string line;
        detail::append_head(line, level, state_->name);
        detail::append_json_text(line, text);
        line += ",\"thread\":";
        detail::append_json_text(line, detail::this_thread_name());
        if (const Context* const here = detail::context_here(); here != nullptr) {
            if (const Trace trace = here->trace()) {
                line += ",\"trace_id\":\"";
                detail::append_hex(line, trace.trace_id);
                line += "\",\"span_id\":\"";
                detail::append_hex(line, trace.span_id);
                line += '"';
            }
        }
        line += fields;
        line += "}\n";
        state_->to->write(line);
    } catch (...) { static_cast<void>(0); } // Out of memory: a log call never throws.
}

Logger& Logs::logger(std::string_view name) { return state_->logger(name); }

} // namespace jumper
