#include "stream.hpp"

#include <asio/buffer.hpp>

#include <algorithm>
#include <cstring>
#include <utility>

namespace jumper::detail {

stream::stream(loop& home, asio::ip::tcp::socket socket, std::chrono::milliseconds often)
    : home_(home), socket_(std::move(socket)), timer_(home.io), often_(often) {
    asio::error_code ignored; // The other side may be gone already. The first read says so.
    socket_.non_blocking(true, ignored);
    socket_.set_option(asio::ip::tcp::no_delay(true), ignored);
}

void stream::wake() {
    if (task_base* const task = std::exchange(waiting_, nullptr)) home_.run(*task);
    else if (watcher_ != nullptr) watcher_->changed();
}

void stream::want() {
    if (reads_ || ended_) return;
    if (from_ != 0) {
        std::memmove(room_.get(), room_.get() + from_, to_ - from_);
        to_ -= std::exchange(from_, 0);
    }
    if (to_ == size) return;
    reads_ = true;
    socket_.async_read_some(asio::buffer(room_.get() + to_, size - to_), [self = shared_from_this()](const asio::error_code& failed, std::size_t count) {
        self->reads_ = false;
        self->to_ += count;
        if (failed) self->ended_ = true;
        self->wake();
    });
}

std::size_t stream::send_now(std::string_view text) {
    asio::error_code failed;
    const std::size_t sent = socket_.write_some(asio::buffer(text), failed);
    if (failed && failed != asio::error::would_block && failed != asio::error::try_again) ended_ = true;
    return sent;
}
void stream::want_room() {
    if (waits_for_room_ || ended_) return;
    waits_for_room_ = true;
    socket_.async_wait(asio::ip::tcp::socket::wait_write, [self = shared_from_this()](const asio::error_code& failed) {
        self->waits_for_room_ = false;
        if (failed) self->ended_ = true;
        self->wake();
    });
}
void stream::end_sending() noexcept {
    asio::error_code ignored;
    socket_.shutdown(asio::ip::tcp::socket::shutdown_send, ignored);
}
void stream::close() noexcept {
    ended_ = true;
    due_ = clock::time_point::max();
    asio::error_code ignored;
    socket_.close(ignored); // Ends the read and the wait for room, whose handlers hold this object.
    timer_.cancel();
}

void stream::limit(std::chrono::milliseconds from_now) {
    late_ = false;
    due_ = clock::now() + from_now;
    if (due_ < armed_) look_at_the_time();
}
void stream::look_at_the_time() {
    if (ended_ && !socket_.is_open()) return;
    armed_ = std::min(due_, clock::now() + often_);
    timer_.expires_at(armed_);
    timer_.async_wait([self = shared_from_this()](const asio::error_code& stopped) {
        if (stopped) return; // Closed, or armed anew.
        self->armed_ = clock::time_point::max();
        const bool is_late = clock::now() >= self->due_;
        if (is_late) self->no_limit(), self->late_ = true;
        self->look_at_the_time();
        if (is_late) self->wake();
    });
}

} // namespace jumper::detail
