// The wait for a socket that the client library owns. For the library's own sources only.
#pragma once

#include "async/src/engine.hpp"

#ifdef _WIN32
#include <asio/detail/socket_types.hpp>
#include <asio/windows/object_handle.hpp>
#else
#include <asio/posix/stream_descriptor.hpp>
#include <fcntl.h>
#endif

#include <memory>
#include <optional>
#include <stdexcept>
#include <stop_token>

namespace jumper::detail {

enum class wanted : unsigned char { read, write, either };

// The library may close its socket in any of its calls, and the number then belongs to somebody else. An event loop that
// still watched that number would take the socket of a stranger out. So nothing here holds the number after a wait.
class watched_socket {
public:
    struct ready_wait : own_wait {
        ready_wait(watched_socket& of, int socket, wanted what) : from(of), number(socket), want(what) {}
        watched_socket& from;
        int number;
        wanted want;
        std::shared_ptr<wake_state> wake;
        std::optional<std::stop_callback<wake_call>> on_stop;
        std::stop_token stop;

        bool await_ready() const noexcept { return false; }
        template <class P> bool await_suspend(std::coroutine_handle<P> waiting) {
            task_base& task = waiting.promise();
            stop = task.context.stop_token();
            if (stop.stop_requested()) return false;
            if (number < 0) throw std::runtime_error("the client library has no socket");
            if (from.watch(home_of(task), number, want)) return false;
            wake = std::make_shared<wake_state>(task);
            // On any event, also a failure: the library looks at the socket, and tells.
            from.wait(want, [woken = wake](const asio::error_code& ended) {
                if (ended != asio::error::operation_aborted && !woken->claimed.exchange(true)) home_of(*woken->task).run(*woken->task);
            });
            on_stop.emplace(stop, wake_call{wake});
            return true;
        }
        void await_resume() {
            on_stop.reset();
            if (wake) from.rest(number);
            if (stop.stop_requested()) throw Cancelled{};
        }
    };
    ready_wait ready(int socket, wanted want) { return {*this, socket, want}; }

#ifdef _WIN32
    void let_go() noexcept {}

private:
    // The system tells an event of its own about the socket, and the loop waits for that event. A socket that a completion
    // port has once taken cannot be given back while a read is pending, so asio's own socket is no way here.
    bool watch(loop& home, int number, wanted want) {
        const auto socket = static_cast<SOCKET>(number);
        if (!event_) {
            const HANDLE made = CreateEventW(nullptr, FALSE, FALSE, nullptr);
            if (made == nullptr) throw std::runtime_error("no event for a socket");
            event_.emplace(home.io, made);
        }
        ResetEvent(event_->native_handle());
        const long events = FD_CLOSE | (want != wanted::write ? FD_READ : 0) | (want != wanted::read ? FD_WRITE | FD_CONNECT : 0);
        if (WSAEventSelect(socket, event_->native_handle(), events) != 0) return true; // The library will say what is wrong with it.
        // What was there before is not always told again: a connection that has closed, for one.
        fd_set reads, writes, breaks;
        FD_ZERO(&reads);
        FD_ZERO(&writes);
        FD_ZERO(&breaks);
        if (want != wanted::write) FD_SET(socket, &reads);
        if (want != wanted::read) FD_SET(socket, &writes);
        FD_SET(socket, &breaks);
        const timeval at_once{0, 0};
        if (select(0, &reads, &writes, &breaks, &at_once) == 0) return false;
        WSAEventSelect(socket, nullptr, 0);
        return true;
    }
    template <class F> void wait(wanted, const F& on_event) { event_->async_wait(on_event); }
    void rest(int number) noexcept {
        asio::error_code ignored;
        event_->cancel(ignored);
        WSAEventSelect(static_cast<SOCKET>(number), nullptr, 0);
    }
    std::optional<asio::windows::object_handle> event_;
#else
    // Before a call that may close the socket and open another with the same number: at the login, and for a cancel request.
    void let_go() noexcept {
        second_.reset();
        number_ = -1;
    }

private:
    // The loop watches a second handle of the same socket, which nobody else closes.
    bool watch(loop& home, int number, wanted) {
        if (number == number_ && second_) return false;
        let_go();
        const int mine = fcntl(number, F_DUPFD_CLOEXEC, 0);
        if (mine < 0) throw std::runtime_error("no second handle of a socket");
        second_.emplace(home.io, mine);
        number_ = number;
        return false;
    }
    template <class F> void wait(wanted want, const F& on_event) {
        if (want != wanted::write) second_->async_wait(asio::posix::stream_descriptor::wait_read, on_event);
        if (want != wanted::read) second_->async_wait(asio::posix::stream_descriptor::wait_write, on_event);
    }
    void rest(int) noexcept {
        asio::error_code ignored;
        second_->cancel(ignored); // The other of two, or both after a request to end.
    }
    std::optional<asio::posix::stream_descriptor> second_;
    int number_ = -1;
#endif
};

} // namespace jumper::detail
