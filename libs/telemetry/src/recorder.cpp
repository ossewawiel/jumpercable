#include "recorder.hpp"

#include "async/src/engine.hpp"
#include "base/src/ids.hpp"
#include "base/src/text.hpp"

#include <algorithm>
#include <iterator>
#include <limits>
#include <new>

namespace jumper {
namespace detail {

std::string_view cut(std::string_view text, std::size_t most) noexcept {
    if (text.size() <= most) return text;
    std::size_t end = most;
    while (end > 0 && most - end < 4 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) --end;
    return text.substr(0, (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80 ? most : end); // No UTF-8 at all: cut anywhere.
}

// ---- What a running span gets.

void span_state::put(std::string_view called, const attribute_value& given) noexcept {
    if (!is_sampled) return;
    switch (given.kind) {
    case attribute_value::value_kind::text: return put(called, given.text);
    case attribute_value::value_kind::whole:
    case attribute_value::value_kind::natural:
    case attribute_value::value_kind::real:
    case attribute_value::value_kind::truth: break;
    }
    value is;
    if (given.kind == attribute_value::value_kind::whole) is = static_cast<std::int64_t>(given.whole);
    else if (given.kind == attribute_value::value_kind::natural) // OTLP has no number without a sign.
        is = static_cast<std::int64_t>(std::min<unsigned long long>(given.natural, static_cast<unsigned long long>(std::numeric_limits<std::int64_t>::max())));
    else if (given.kind == attribute_value::value_kind::real) is = given.real;
    else is = given.natural != 0;
    try {
        const std::lock_guard lock(mutex);
        if (has_ended) return;
        const auto found = std::find_if(attributes.begin(), attributes.end(), [called](const attribute& one) { return one.name == called; });
        if (found != attributes.end()) found->is = std::move(is);
        else if (attributes.size() < most_attributes) attributes.push_back({called, std::move(is)});
        else ++lost;
    } catch (const std::bad_alloc&) {} // A span with one fact less, and a program that goes on.
}
void span_state::put(std::string_view called, std::string_view text) noexcept {
    if (!is_sampled) return;
    try {
        std::string kept(cut(text, longest_text));
        const std::lock_guard lock(mutex);
        if (has_ended) return;
        const auto found = std::find_if(attributes.begin(), attributes.end(), [called](const attribute& one) { return one.name == called; });
        if (found == attributes.end() && attributes.size() >= most_attributes) {
            ++lost;
            return;
        }
        bytes += kept.size();
        if (found != attributes.end()) found->is = std::move(kept);
        else attributes.push_back({called, std::move(kept)});
    } catch (const std::bad_alloc&) {}
}
void span_state::fail(std::string_view type, bool wins) noexcept {
    if (!is_sampled) return;
    try {
        const std::lock_guard lock(mutex);
        if (has_ended || (is_error && !wins)) return;
        is_error = true;
        error_type = type;
    } catch (const std::bad_alloc&) {}
}

// ---- Begin and end.

void telemetry_state::begin(context_state& of, std::string_view name, span_kind kind, bool has_callers_trace) {
    const bool goes_on = kind == span_kind::internal ? static_cast<bool>(of.trace) : has_callers_trace && plan.follows_caller;
    Trace trace = goes_on ? of.trace : new_trace();
    const bool begins_here = kind == span_kind::server || !goes_on; // The spans inside do what their first span does.
    if (begins_here && !(goes_on && plan.sampler.asks_the_caller)) {
        std::uint64_t last = 0;
        for (std::size_t at = 8; at < 16; ++at) last = last << 8 | trace.trace_id[at];
        trace.flags = last >> 1 < plan.sampler.below ? 1 : 0;
    }
    trace.flags &= 1;
    std::array<unsigned char, 8> parent{};
    if (goes_on) {
        parent = trace.span_id;
        make_id(trace.span_id);
    }
    of.trace = trace;
    of.span = nullptr;
    const bool is_sampled = trace.flags != 0 && plan.sends;
    if (!is_sampled && kind == span_kind::server) return; // Its context holds all that is left of it.
    of.span = std::make_shared<span_state>(*this, cut(is_sampled ? name : std::string_view{}, longest_text), kind);
    span_state& span = *of.span;
    span.trace = trace;
    span.parent = parent;
    if (!is_sampled) return;
    span.is_sampled = true;
    span.attributes.reserve(kind == span_kind::server ? 8 : 2);
    span.began = std::chrono::system_clock::now();
    span.began_steady = std::chrono::steady_clock::now();
}

void telemetry_state::end(const std::shared_ptr<span_state>& span) noexcept {
    if (!span->is_sampled) return;
    std::size_t size = 0;
    {
        const std::lock_guard lock(span->mutex);
        if (std::exchange(span->has_ended, true)) return;
        span->took = std::chrono::steady_clock::now() - span->began_steady;
        size = span->bytes;
    }
    if (closed.load()) {
        stopped.fetch_add(1);
        return;
    }
    bool is_full_batch = false;
    try {
        const std::lock_guard lock(mutex_);
        if (queue_.size() >= plan.queue || bytes_ + size > most_waiting_bytes) {
            queue_full.fetch_add(1);
            return;
        }
        queue_.push_back(span);
        bytes_ += size;
        is_full_batch = queue_.size() == plan.batch;
    } catch (const std::bad_alloc&) {
        queue_full.fetch_add(1);
        return;
    }
    if (is_full_batch && on_full_batch) on_full_batch();
}

telemetry_state::batch telemetry_state::take(std::size_t most) {
    batch out;
    const std::lock_guard lock(mutex_);
    if (queue_.size() <= most) out.swap(queue_);
    else {
        const auto end = queue_.begin() + static_cast<std::ptrdiff_t>(most);
        out.assign(std::make_move_iterator(queue_.begin()), std::make_move_iterator(end));
        queue_.erase(queue_.begin(), end);
    }
    for (const std::shared_ptr<span_state>& one : out) bytes_ -= one->bytes; // They have ended, so nobody changes them.
    return out;
}
std::size_t telemetry_state::waiting() const {
    const std::lock_guard lock(mutex_);
    return queue_.size();
}

// ---- The scope of `Telemetry::span`.

namespace {
span_state* begin_here(telemetry_state& telemetry, span_name name) {
    if (!telemetry.plan.records) return nullptr;
    auto made = copy_of(Context::current());
    telemetry.begin(*made, name.text(), span_kind::internal, false);
    span_state* const span = made->span.get();
    span->inner = Context(std::move(made));
    return span;
}
} // namespace

span_scope::span_scope(telemetry_state& telemetry, span_name name) : span_(begin_here(telemetry, name)) {
    if (span_ == nullptr) return;
    span_->is_plain = true;
    span_->before = use_context(&span_->inner);
}
span_scope::span_scope(telemetry_state& telemetry, span_name name, task_base& work) : span_(begin_here(telemetry, name)) {
    if (span_ != nullptr) run_under(work, span_->inner);
}
span_scope::~span_scope() {
    if (span_ == nullptr) return;
    if (span_->is_plain) use_context(span_->before);
    const Context last = std::move(span_->inner); // It may hold the span alone.
    span_->telemetry.end(last.state()->span);
}
void span_scope::failed_by_what_is_caught() noexcept {
    if (span_ == nullptr || !span_->is_sampled) return;
    try {
        throw;
    } catch (const Cancelled&) {} catch (const Error& known) {
        span_->fail(known.code().text(), false);
    } catch (...) { span_->fail("_OTHER", false); }
}

} // namespace detail

Span Span::current() noexcept {
    const Context* const here = detail::context_here();
    return Span(here != nullptr && here->state() ? here->state()->span.get() : nullptr);
}
void Span::put(const Attribute& one) noexcept {
    if (state_ != nullptr) state_->put(one.name(), one.value());
}
void Span::failed(std::string_view type) noexcept {
    if (state_ != nullptr) state_->fail(type, true);
}

std::uint64_t Telemetry::dropped_spans() const noexcept { return state_->queue_full + state_->export_failed + state_->stopped; }
Telemetry& Telemetry::none() noexcept {
    // Never destroyed: a static object of the program may use it to the end.
    static detail::telemetry_state& state = *new detail::telemetry_state([] {
        detail::telemetry_plan plan;
        plan.records = false;
        return plan;
    }());
    static Telemetry& made = *new Telemetry(state);
    return made;
}

} // namespace jumper
