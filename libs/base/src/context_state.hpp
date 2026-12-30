// What a context is made from. For the library's own sources only.
#pragma once

#include <jumper/base/context.hpp>

#include <chrono>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>

namespace jumper::detail {

// What a task of a scope calls its work. The scope reads it for the report of a scope that was not stopped.
struct work_name {
    std::mutex mutex;
    std::string name;
};

struct span_state; // Of jumper-telemetry.

struct context_state {
    Identity identity;
    Trace trace;
    std::shared_ptr<span_state> span; // The span with the id of `trace`. Null: nobody records.
    std::string name;
    std::stop_token stop; // Asked to stop: the work is cancelled, or its time is over.
    std::optional<std::chrono::steady_clock::time_point> deadline;
    bool plain_waits = false;     // A thread of the plain pool waits for this work.
    bool never_queues = false;    // Its plain calls run at once or not at all: a health check (D-82).
    const void* scope = nullptr;  // The scope whose task this work is, or is awaited by.
    std::shared_ptr<work_name> work;
};

std::shared_ptr<context_state> copy_of(const Context& context);
// The context in use on this thread. Null: none. It is not kept: a task can go on on another thread.
const Context* context_here() noexcept;
const Context* use_context(const Context* wanted) noexcept; // Gives the one before.
// Asks work to end. A callback of the user on the token runs inside this call, and sees no request there (CTX-02).
void ask_to_stop(std::stop_source& source) noexcept;

} // namespace jumper::detail
