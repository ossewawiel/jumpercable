#include "listener.hpp"

#include <asio/ip/v6_only.hpp>

#include <chrono>
#include <future>
#include <utility>

namespace jumper::detail {

listener::listener(loop& home, Logger& log, std::function<loop&()> next, std::function<bool(loop&, asio::ip::tcp::socket)> accepted)
    : home_(home), log_(log), next_(std::move(next)), accepted_(std::move(accepted)), acceptor_(home.io), pause_(home.io) {}

void listener::open(const std::string& address, unsigned short port) {
    using asio::ip::tcp;
    const auto try_to_open = [this](const tcp::endpoint& at, bool both_families) {
        acceptor_.open(at.protocol());
        if (both_families) acceptor_.set_option(asio::ip::v6_only(false));
#if defined(_WIN32)
        // Without it, another program on this machine can take the same port and answer our callers.
        acceptor_.set_option(asio::detail::socket_option::boolean<SOL_SOCKET, SO_EXCLUSIVEADDRUSE>(true));
#else
        acceptor_.set_option(tcp::acceptor::reuse_address(true)); // A restart need not wait for the old connections to time out.
#endif
        acceptor_.bind(at);
        acceptor_.listen();
    };
    if (!address.empty()) {
        try_to_open({asio::ip::make_address(address), port}, false);
    } else {
        try {
            try_to_open({tcp::v6(), port}, true);
        } catch (const std::system_error& failed) {
            if (failed.code() == asio::error::address_in_use || failed.code() == asio::error::access_denied) throw;
            asio::error_code ignored;
            acceptor_.close(ignored);
            try_to_open({tcp::v4(), port}, false); // A machine without IPv6.
        }
    }
    port_ = acceptor_.local_endpoint().port();
}

void listener::start() {
    asio::post(home_.io, [self = shared_from_this()] { self->accept(); });
}

void listener::accept() {
    if (closed_) return;
    loop& target = next_();
    acceptor_.async_accept(target.io, [self = shared_from_this(), &target](const asio::error_code& failed, asio::ip::tcp::socket socket) {
        if (self->closed_ || failed == asio::error::operation_aborted) return;
        if (failed) { // Such as too many open files. Try again soon, and do not spin.
            self->log_.warn("no connection was accepted: {said}", failed.message());
            self->pause_.expires_after(std::chrono::milliseconds{100});
            self->pause_.async_wait([self](const asio::error_code& stopped) {
                if (!stopped) self->accept();
            });
            return;
        }
        bool more = true;
        try {
            more = self->accepted_(target, std::move(socket));
        } catch (const std::exception& refused) { self->log_.error("a connection was dropped: {said}", refused.what()); }
        if (more) self->accept();
        else self->paused_ = true;
    });
}

void listener::go_on() {
    asio::post(home_.io, [self = shared_from_this()] {
        if (std::exchange(self->paused_, false)) self->accept();
    });
}

void listener::close() {
    const auto done = std::make_shared<std::promise<void>>();
    asio::post(home_.io, [this, done] {
        closed_ = true;
        asio::error_code ignored;
        acceptor_.close(ignored);
        pause_.cancel();
        port_ = 0;
        done->set_value();
    });
    done->get_future().wait();
}

} // namespace jumper::detail
