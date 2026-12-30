// Sends the spans that wait to the collector. For the library's own sources only.
//
// How it works: one task for the life of the application. It sleeps until a batch is full or the delay is over, takes what
// waits, and sends it with one POST on a connection of its own. So one batch is on its way at a time, and while the collector
// is slow the queue fills and then drops. Nothing here runs on the thread of a request.
#pragma once

#include "recorder.hpp"

#include <jumper/async/async.hpp>
#include <jumper/log/log.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>

namespace jumper::detail {

class span_exporter {
public:
    span_exporter(telemetry_state& state, EventLoops& loops, Logs& logs);
    ~span_exporter() { state_.on_full_batch = nullptr; }
    span_exporter(const span_exporter&) = delete;
    span_exporter& operator=(const span_exporter&) = delete;
    void start();
    void stop(std::chrono::milliseconds limit); // One last send. It keeps to its limit whatever the collector does.

private:
    using clock = std::chrono::steady_clock;
    // What came of one try. `status` 0: no answer.
    struct outcome {
        int status = 0;
        const char* why = ""; // A word for the log: `connection`, `answer`, `time`.
        bool may_try_again = false;
        bool arrived() const noexcept { return status >= 200 && status < 300; }
    };
    Task<> run();
    Task<> send(telemetry_state::batch spans);
    Task<outcome> attempt(std::shared_ptr<const std::string> message);
    Task<outcome> attempt_in(std::chrono::nanoseconds limit, std::shared_ptr<const std::string> message);
    Task<> until_the_stop_is_over(); // Ends when the stop has begun and its time is over.
    Completion<> next_call();
    void call();

    telemetry_state& state_;
    Logger& log_;
    std::mutex mutex_; // Guards `called_`, `is_called_` and `is_over_`.
    Completion<> called_;
    bool is_called_ = false;
    std::condition_variable over_;
    bool is_over_ = false, has_started_ = false;
    Completion<> stopping_;
    std::atomic<bool> stops_{false};
    clock::time_point stop_ends_; // Written before `stopping_` completes.
    bool was_down_ = false;       // Of the task alone.
    TaskScope work_;              // The last member: its task uses the others.
};

} // namespace jumper::detail
