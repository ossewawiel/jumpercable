// A port that accepts connections. For the library's own sources only.
#pragma once

#include "async/src/engine.hpp"

#include <asio/ip/tcp.hpp>

#include <functional>
#include <memory>
#include <string>

namespace jumper::detail {

class listener : public std::enable_shared_from_this<listener> {
public:
    // `next` gives the loop of the next connection, and `accepted` takes it. It returns false to pause: `go_on` ends the pause.
    // Both run on the thread of `home`.
    listener(loop& home, Logger& log, std::function<loop&()> next, std::function<bool(loop&, asio::ip::tcp::socket)> accepted);

    // An empty address: every address, of IPv6 and IPv4. It throws std::system_error.
    void open(const std::string& address, unsigned short port);
    int port() const noexcept { return port_; }
    void start();
    void go_on(); // From any thread.
    void close(); // From any thread but an event loop. When it returns, the port is closed and nothing is accepted.

private:
    void accept();
    loop& home_;
    Logger& log_;
    std::function<loop&()> next_;
    std::function<bool(loop&, asio::ip::tcp::socket)> accepted_;
    asio::ip::tcp::acceptor acceptor_;
    asio::steady_timer pause_;
    int port_ = 0;
    bool paused_ = false, closed_ = false; // Only on the thread of `home`.
};

} // namespace jumper::detail
