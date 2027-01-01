// The spans that run and the spans that wait for the collector. For the library's own sources only.
//
// How it works:
//   - A span is a context: `Telemetry::span` runs the work under a copy of the context with a new span id. The context
//     holds the span, so `Span::current()` finds it on whichever thread the work goes on.
//   - A trace that is not sampled gets the new ids too, for its log lines, and records nothing.
//   - At its end a sampled span goes into the queue as it is. A queue that is full drops it and counts it. Nobody waits:
//     the lock guards a push and a swap, and never a call to the system.
#pragma once

#include "settings.hpp"

#include "base/src/context_state.hpp"

#include <jumper/telemetry/telemetry.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace jumper::detail {

inline constexpr std::size_t most_attributes = 128, longest_text = 1024;
// The most that the texts of the waiting spans may take together. The queue counts spans, and one span can have 128 kB.
inline constexpr std::size_t most_waiting_bytes = 8 << 20;

enum class span_kind : unsigned char { internal = 1, server = 2 }; // The numbers of OTLP.

struct span_state {
    using value = std::variant<std::int64_t, double, bool, std::string>;
    struct attribute {
        std::string_view name; // A text in quotes, so it lives as long as the program.
        value is;
    };
    span_state(telemetry_state& of, std::string_view called, span_kind is) : telemetry(of), name(called), kind(is) {}

    telemetry_state& telemetry; // Not used after the end.
    const std::string name;
    const span_kind kind;
    bool is_sampled = false;
    Trace trace;                              // Its own ids.
    std::array<unsigned char, 8> parent{};    // All zero: the first span of its trace.
    std::chrono::system_clock::time_point began;
    std::chrono::steady_clock::time_point began_steady;
    std::chrono::nanoseconds took{};

    std::mutex mutex; // Guards what follows until the end: tasks that run side by side may share a span.
    bool has_ended = false, is_error = false;
    std::string error_type;
    std::vector<attribute> attributes;
    std::size_t bytes = 0;    // Of its texts.
    std::uint32_t lost = 0; // Attributes beyond the limit.

    Context inner;                   // What its work runs under. The span empties it at its end, for it holds this object.
    const Context* before = nullptr; // Around plain code: what the thread had in use.
    bool is_plain = false;

    void put(std::string_view name, const attribute_value& given) noexcept;
    void put(std::string_view name, std::string_view text) noexcept;
    void fail(std::string_view type, bool wins) noexcept;

private:
    void keep(std::string_view name, value is);
};

struct telemetry_state {
    explicit telemetry_state(telemetry_plan wanted) : plan(std::move(wanted)) {}
    const telemetry_plan plan;

    // The span of a request, or of code of the program. It begins now. `of` becomes the context of its work. A request that
    // is not sampled gets its ids and no span.
    void begin(context_state& of, std::string_view name, span_kind kind, bool has_callers_trace);
    void end(const std::shared_ptr<span_state>& span) noexcept;

    using batch = std::vector<std::shared_ptr<span_state>>;
    batch take(std::size_t most);
    std::size_t waiting() const;
    std::function<void()> on_full_batch; // Set before the first span. It is called without the lock.
    // Spans that were sampled and never arrived.
    std::atomic<std::uint64_t> queue_full{0}, export_failed{0}, stopped{0};
    std::atomic<bool> closed{false}; // The last send is over.

private:
    mutable std::mutex mutex_;
    batch queue_;
    std::size_t bytes_ = 0;
};

// The longest beginning of the text that has at most this many bytes and ends with a whole character.
std::string_view cut(std::string_view text, std::size_t most) noexcept;

} // namespace jumper::detail
