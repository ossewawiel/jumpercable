// A server that speaks as much of PostgreSQL's protocol as a test needs, and that lies where the test wants it to. It uses
// nothing of the library and nothing of PostgreSQL.
#pragma once

#include <asio/buffer.hpp>
#include <asio/io_context.hpp>
#include <asio/ip/tcp.hpp>
#include <asio/read.hpp>
#include <asio/write.hpp>

#include <atomic>
#include <cstdint>
#include <functional>
#include <list>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace fake {

inline std::string number(std::uint32_t value, int bytes = 4) {
    std::string made;
    for (int at = bytes - 1; at >= 0; --at) made += static_cast<char>((value >> (8 * at)) & 0xff);
    return made;
}
inline std::string message(char type, const std::string& body) { return type + number(static_cast<std::uint32_t>(body.size() + 4)) + body; }
inline std::string text(std::string_view value) { return std::string(value) + '\0'; }
inline std::string setting(std::string_view name, std::string_view value) { return message('S', text(name) + text(value)); }
inline std::string failure(std::string_view code, std::string_view said, std::string_view severity = "ERROR", const std::string& more = {}) {
    return message('E', "S" + text(severity) + "V" + text(severity) + "C" + text(code) + "M" + text(said) + more + '\0');
}
inline std::string ready(char state = 'I') { return message('Z', std::string(1, state)); }
inline std::string columns(const std::vector<std::pair<std::string, std::uint32_t>>& all) {
    std::string body = number(static_cast<std::uint32_t>(all.size()), 2);
    for (const auto& [name, type] : all) body += text(name) + number(0) + number(0, 2) + number(type) + number(0xffff, 2) + number(0xffffffff) + number(0, 2);
    return message('T', body);
}
inline std::string row(const std::vector<std::string>& values) {
    std::string body = number(static_cast<std::uint32_t>(values.size()), 2);
    for (const std::string& one : values) body += number(static_cast<std::uint32_t>(one.size())) + one;
    return message('D', body);
}
inline std::string welcome() {
    return message('R', number(0)) + setting("server_version", "17.0") + setting("TimeZone", "UTC") + setting("DateStyle", "ISO, YMD") + setting("client_encoding", "UTF8") +
           setting("standard_conforming_strings", "on") + message('K', number(1) + number(2)) + ready();
}

// One connection, as the server sees it. Every call throws when the client is gone.
class peer {
public:
    explicit peer(asio::ip::tcp::socket socket) : socket_(std::move(socket)) {}
    std::string bytes(std::size_t count) {
        std::string made(count, '\0');
        asio::read(socket_, asio::buffer(made));
        return made;
    }
    std::uint32_t whole() {
        const std::string four = bytes(4);
        std::uint32_t made = 0;
        for (const char one : four) made = made << 8 | static_cast<unsigned char>(one);
        return made;
    }
    // The first packet: its code, and the rest.
    std::pair<std::uint32_t, std::string> first() {
        const std::uint32_t size = whole(), code = whole();
        return {code, bytes(size - 8)};
    }
    std::pair<char, std::string> next() {
        const char type = bytes(1)[0];
        const std::uint32_t size = whole();
        return {type, bytes(size - 4)};
    }
    void send(const std::string& what) { asio::write(socket_, asio::buffer(what)); }
    void wait_until_gone() {
        for (;;) static_cast<void>(bytes(1));
    }
    void shut() {
        asio::error_code ignored;
        socket_.shutdown(asio::ip::tcp::socket::shutdown_both, ignored);
    }

private:
    asio::ip::tcp::socket socket_;
};

class server {
public:
    // `answers` gives the answer to a statement that runs, with everything up to `ready`. It may also throw to close.
    using statement = std::function<void(peer&, const std::string& text, std::vector<std::string> values)>;
    using login = std::function<void(peer&)>;

    explicit server(statement answers, login greets = [](peer& one) { one.send(welcome()); }) : answers_(std::move(answers)), greets_(std::move(greets)) {
        thread_ = std::thread([this] {
            for (;;) {
                asio::error_code failed;
                asio::ip::tcp::socket socket(io_);
                acceptor_.accept(socket, failed);
                if (failed || closing_) return;
                const std::lock_guard lock(mutex_);
                peers_.emplace_back(std::move(socket));
                threads_.emplace_back([this, &one = peers_.back()] { serve(one); });
            }
        });
    }
    ~server() {
        closing_ = true;
        try {
            asio::io_context io;
            asio::ip::tcp::socket(io).connect(acceptor_.local_endpoint()); // Wakes `accept`.
        } catch (...) {}
        thread_.join();
        for (peer& one : peers_) one.shut();
        for (std::thread& one : threads_) one.join();
    }
    int port() const { return acceptor_.local_endpoint().port(); }

    std::atomic<int> logins{0}, cancels{0}, prepares{0}, runs{0}, passwords{0};
    std::atomic<bool> cancel_hangs{false}, next_prepare_times_out{false};
    std::string startup() {
        const std::lock_guard lock(mutex_);
        return startup_;
    }
    std::vector<std::string> plain_statements() {
        const std::lock_guard lock(mutex_);
        return plain_;
    }
    std::vector<std::string> closed() { // The names of the statements that the client let go.
        const std::lock_guard lock(mutex_);
        return closed_;
    }

private:
    void serve(peer& one) {
        try {
            auto [code, body] = one.first();
            if (code == 80877102) { // A cancel request.
                ++cancels;
                if (cancel_hangs) one.wait_until_gone();
                one.shut();
                return;
            }
            {
                const std::lock_guard lock(mutex_);
                startup_ = body;
            }
            ++logins;
            greets_(one);
            std::map<std::string, std::string> names;
            for (;;) {
                auto [type, what] = one.next();
                if (type == 'p') ++passwords;
                else if (type == 'X') break;
                else if (type == 'Q') {
                    {
                        const std::lock_guard lock(mutex_);
                        plain_.push_back(what.substr(0, what.size() - 1));
                    }
                    one.send(message('C', text("SET")) + ready());
                } else if (type == 'P') {
                    const std::string name = what.c_str();
                    names[name] = what.c_str() + name.size() + 1;
                    ++prepares;
                    auto [then, more] = one.next();
                    if (then == 'S' && next_prepare_times_out.exchange(false)) one.send(failure("57014", "canceling statement due to user request") + ready());
                    else if (then == 'S') one.send(message('1', "") + ready());
                    else run(one, more, names); // Without a name: all in one.
                } else if (type == 'C') {
                    {
                        const std::lock_guard lock(mutex_);
                        closed_.emplace_back(what.c_str() + 1);
                    }
                    names.erase(what.c_str() + 1);
                    while (one.next().first != 'S') {}
                    one.send(message('3', "") + ready());
                } else if (type == 'B') run(one, what, names);
            }
        } catch (const std::exception&) {}
        one.shut();
    }
    void run(peer& one, const std::string& bind, const std::map<std::string, std::string>& names) {
        ++runs;
        const std::string name = bind.c_str() + 1; // The portal has no name.
        while (one.next().first != 'S') {}
        answers_(one, names.at(name), read_values(bind.substr(name.size() + 2)));
    }
    static std::vector<std::string> read_values(std::string_view from) {
        const auto take = [&from](std::size_t bytes) {
            std::uint32_t made = 0;
            for (const char one : from.substr(0, bytes)) made = made << 8 | static_cast<unsigned char>(one);
            from.remove_prefix(bytes);
            return made;
        };
        for (std::uint32_t formats = take(2); formats != 0; --formats) take(2);
        std::vector<std::string> values;
        for (std::uint32_t left = take(2); left != 0; --left) {
            const std::uint32_t size = take(4);
            values.emplace_back(size == 0xffffffff ? std::string_view{"(null)"} : from.substr(0, size));
            if (size != 0xffffffff) from.remove_prefix(size);
        }
        return values;
    }

    asio::io_context io_;
    asio::ip::tcp::acceptor acceptor_{io_, {asio::ip::make_address("127.0.0.1"), 0}};
    std::atomic<bool> closing_{false};
    std::mutex mutex_;
    std::string startup_;
    std::vector<std::string> plain_, closed_;
    std::list<peer> peers_;
    std::list<std::thread> threads_;
    statement answers_;
    login greets_;
    std::thread thread_;
};

} // namespace fake
