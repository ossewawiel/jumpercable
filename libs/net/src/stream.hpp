// One connection on one event loop. For the library's own sources only.
//
// Everything here runs on the thread of that loop: the handlers of the system, the timer, and the task that owns the
// connection. So nothing needs a lock, and between a look at a stream and the wait for its next change nothing can
// happen: `while (!enough(line->arrived())) { line->want(); co_await line->change(); }` misses nothing.
#pragma once

#include "async/src/engine.hpp"

#include <asio/ip/tcp.hpp>

#include <chrono>
#include <cstddef>
#include <memory>
#include <string_view>

namespace jumper::detail {

// Hears of a change while the task that owns the stream waits for something else, such as an answer.
struct stream_watcher {
    virtual void changed() noexcept = 0;

protected:
    ~stream_watcher() = default;
};

class stream : public std::enable_shared_from_this<stream> {
public:
    using clock = std::chrono::steady_clock;
    // `often`: how often the timer looks at the limit, at the latest. A limit that is not shorter costs no timer of its own.
    stream(loop& home, asio::ip::tcp::socket socket, std::chrono::milliseconds often);

    // ---- What arrives.
    std::string_view arrived() const noexcept { return {room_.get() + from_, to_ - from_}; } // What nobody took yet.
    void take(std::size_t count) noexcept { from_ += count; }
    void want();                                    // Reads on, when there is room and no read runs.
    bool ended() const noexcept { return ended_; } // The other side sends no more, or the connection is closed or broken.

    // ---- What is sent.
    std::size_t send_now(std::string_view text); // How many of them the system took. It never waits.
    void want_room();                             // A change comes when the system takes bytes again.
    void end_sending() noexcept;
    void close() noexcept; // No change comes for it.

    // ---- Time. There is one limit at a time.
    void limit(std::chrono::milliseconds from_now);
    void no_limit() noexcept { due_ = clock::time_point::max(); }
    bool late() const noexcept { return late_; }

    // ---- The next change: bytes, the end, room to send, or a limit that is over.
    struct change_wait : own_wait {
        stream& of;
        explicit change_wait(stream& from) noexcept : of(from) {}
        bool await_ready() const noexcept { return false; }
        template <class P> void await_suspend(std::coroutine_handle<P> waiting) noexcept { of.waiting_ = &waiting.promise(); }
        void await_resume() const noexcept {}
    };
    change_wait change() noexcept { return change_wait(*this); }
    void watch(stream_watcher* watcher) noexcept { watcher_ = watcher; }
    void wake(); // Says "changed". From a handler of the loop only.

private:
    void look_at_the_time();
    static constexpr std::size_t size = 4096;
    loop& home_;
    asio::ip::tcp::socket socket_;
    asio::steady_timer timer_;
    const std::chrono::milliseconds often_;
    std::unique_ptr<char[]> room_{new char[size]};
    std::size_t from_ = 0, to_ = 0;
    clock::time_point due_ = clock::time_point::max(), armed_ = clock::time_point::max();
    task_base* waiting_ = nullptr;
    stream_watcher* watcher_ = nullptr;
    bool reads_ = false, waits_for_room_ = false, ended_ = false, late_ = false;
};

} // namespace jumper::detail
