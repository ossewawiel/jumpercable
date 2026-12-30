// A client that sends exactly the bytes that a test gives it. It uses nothing of the library, so it cannot share a fault.
#pragma once

#include <asio/buffer.hpp>
#include <asio/io_context.hpp>
#include <asio/ip/tcp.hpp>
#include <asio/write.hpp>

#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>

struct raw_answer {
    int status = 0; // 0: none came.
    std::string head, body;
    std::string header(std::string_view name) const { // The server writes its names in small letters.
        const std::size_t at = head.find("\r\n" + std::string(name) + ": ");
        if (at == std::string::npos) return {};
        const std::size_t from = at + name.size() + 4;
        return head.substr(from, head.find("\r\n", from) - from);
    }
};

class raw_client {
public:
    explicit raw_client(int port, int receive_buffer = 0) : socket_(io_) {
        socket_.open(asio::ip::tcp::v4());
        if (receive_buffer != 0) socket_.set_option(asio::socket_base::receive_buffer_size(receive_buffer));
        socket_.connect({asio::ip::make_address("127.0.0.1"), static_cast<unsigned short>(port)});
    }
    bool send(std::string_view text) {
        asio::error_code failed;
        asio::write(socket_, asio::buffer(text), failed);
        return !failed;
    }
    void end_sending() {
        asio::error_code ignored;
        socket_.shutdown(asio::ip::tcp::socket::shutdown_send, ignored);
    }
    void reset() {
        socket_.set_option(asio::socket_base::linger(true, 0));
        socket_.close();
    }
    // The next answer. Without a body, for the answer to a HEAD request.
    raw_answer answer(std::chrono::milliseconds limit = std::chrono::seconds{10}, bool has_body = true) {
        raw_answer out;
        const auto until = std::chrono::steady_clock::now() + limit;
        std::size_t end = std::string::npos;
        while ((end = text_.find("\r\n\r\n")) == std::string::npos)
            if (!read(until)) return out;
        out.head = text_.substr(0, end + 2);
        text_.erase(0, end + 4);
        out.status = std::atoi(out.head.c_str() + 9);
        const std::size_t size = has_body ? static_cast<std::size_t>(std::strtoul(out.header("content-length").c_str(), nullptr, 10)) : 0;
        while (text_.size() < size)
            if (!read(until)) break;
        out.body = text_.substr(0, size);
        text_.erase(0, size);
        return out;
    }
    // True when the server ends the connection within the limit. What it still sends is dropped.
    bool closes(std::chrono::milliseconds limit = std::chrono::seconds{10}) {
        const auto until = std::chrono::steady_clock::now() + limit;
        while (read(until)) {}
        return closed_;
    }
    const std::string& left() const noexcept { return text_; }

private:
    bool read(std::chrono::steady_clock::time_point until) {
        if (closed_) return false;
        char room[4096];
        std::optional<std::size_t> got;
        asio::error_code failed;
        socket_.async_read_some(asio::buffer(room), [&](const asio::error_code& error, std::size_t count) { failed = error, got = count; });
        io_.restart();
        io_.run_until(until);
        if (!got) {
            socket_.cancel();
            io_.restart();
            io_.run();
        }
        text_.append(room, *got);
        if (failed && failed != asio::error::operation_aborted) closed_ = true;
        return !failed;
    }
    asio::io_context io_;
    asio::ip::tcp::socket socket_;
    std::string text_;
    bool closed_ = false;
};
