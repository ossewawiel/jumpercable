// Time as a component (TST-04). Code that needs the time of day takes a `jumper::Clock&`, and a test moves the time.
//
//     class Offers {
//     public:
//         explicit Offers(jumper::Clock& clock);                 // app.add<Offers>(jumper::deps<jumper::Clock>{});
//         bool open() const { return clock_.now() < closes_; }
//     };
//
// Rules:
//   - Every application has one `jumper::Clock`. It also drives the waits of jumper-async: `jumper::sleep_for`, and the
//     time limit of `jumper::with_timeout`. So one object moves the time of day and every wait together.
//   - A test puts a `jumper::TestClock` in its place: `app.replace<jumper::Clock>(clock)`. That clock stands still until
//     the test calls `advance`.
//   - The time of a stop is real time, also under a test clock: `jumper.stop.timeout`, the limit of a stop function and
//     the wait of `jumper::TaskScope::stop`. A stop guards against work that hangs, and work hangs in real time.
//   - Only what asks this component moves with a test clock. `std::chrono::system_clock::now()`,
//     `std::this_thread::sleep_for` and a time limit inside another library stay on real time, and so does
//     `jumper.async.blocked-after`.
#pragma once

#include <jumper/base/error.hpp>

#include <chrono>
#include <memory>

// A name in this header may be the same as a global name in the user's file. That is no fault, so the compiler stays quiet about it here.
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(push)
#pragma warning(disable : 4456 4457 4458 4459)
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow"
#endif

namespace jumper {

namespace detail {
struct clock_state; // Only the library sees inside.
} // namespace detail

/// A component that every application has. Take a `jumper::Clock&` where code asks for the time of day.
class Clock {
public:
    /// The time of day. Safe from any thread.
    std::chrono::system_clock::time_point now() const noexcept;

    explicit Clock(detail::clock_state& state) noexcept : state_(&state) {} // For the library.
    detail::clock_state& state() const noexcept { return *state_; }          // For the library.
    Clock(const Clock&) = delete;
    Clock& operator=(const Clock&) = delete;

private:
    detail::clock_state* state_;
};

/// A clock that only a test moves. Build it before the application, so that it lives longer, and give it with
/// `app.replace<jumper::Clock>(clock)`. Two applications may share one test clock.
///
///     jumper::TestClock clock;
///     app.replace<jumper::Clock>(clock);
///     app.start();
///     clock.advance(std::chrono::minutes{5});       // a task that slept for five minutes has done its next step now
class TestClock final : public Clock {
public:
    /// Starts at midnight on 1 January 2000, UTC, or at `start`, and stands still.
    TestClock();
    explicit TestClock(std::chrono::system_clock::time_point start);
    ~TestClock();

    /// Moves the time forward by `by`, and returns when the application is quiet again. Without waiting:
    ///   - First the work that was only just started runs to its first wait. So `advance(0s)` moves no time, and
    ///     returns when every task that a start function or the test started has reached a wait.
    ///   - Every `jumper::sleep_for` and every time limit that falls due on the way ends, in the order of their times.
    ///     For each one, `now()` is the time at which it fell due. A wait that begins during the call and falls due
    ///     inside it ends too: `advance(10 minutes)` runs a loop that sleeps five minutes twice.
    ///   - The work that woke up runs until each task waits again or has ended, also on the pools of `jumper::blocking`
    ///     and `jumper::plain_handler`. Then `advance` returns. So the test looks at the result in its next line.
    ///   - A plain handler that waits in `EventLoops::wait` counts as waiting. A call that blocks on anything else
    ///     keeps `advance` waiting until it returns.
    ///   - It does not wait for threads of your own, and not for an answer from outside the program.
    /// The test's own thread moves the clock, so it does not wait for work that sleeps: `loops.wait(jumper::sleep_for(...))`
    /// in the test never returns under a test clock. Start the work, and call `advance`.
    /// Call it from the test's own thread. From inside work of the application it would wait for itself: that, and a
    /// negative `by`, throws jumper::Error with JUMPER-BASE-0005.
    void advance(std::chrono::nanoseconds by);

private:
    explicit TestClock(std::unique_ptr<detail::clock_state> state);
    std::unique_ptr<detail::clock_state> owned_;
};

namespace codes {
/// `TestClock::advance` with a negative time, or from inside work of the application. Details: `by`.
inline constexpr Code test_clock_refused{"JUMPER-BASE-0005"};
} // namespace codes

} // namespace jumper

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
