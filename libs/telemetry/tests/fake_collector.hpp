// A collector that keeps what it gets, and that lies or hangs where the test wants it to. It reads Protobuf by itself, so it
// cannot share a fault with the library.
#pragma once

#include <asio/buffer.hpp>
#include <asio/io_context.hpp>
#include <asio/ip/tcp.hpp>
#include <asio/read.hpp>
#include <asio/read_until.hpp>
#include <asio/write.hpp>

#include <atomic>
#include <bit>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace fake {

// ---- Protobuf.
struct field {
    unsigned number = 0, type = 0;
    std::uint64_t whole = 0;
    std::string_view bytes{};
};
inline std::uint64_t read_varint(std::string_view& from) {
    std::uint64_t value = 0;
    for (int shift = 0; shift < 64; shift += 7) {
        if (from.empty()) throw std::runtime_error("a number ends early");
        const auto one = static_cast<unsigned char>(from.front());
        from.remove_prefix(1);
        value |= std::uint64_t{one & 0x7Fu} << shift;
        if (one < 0x80) return value;
    }
    throw std::runtime_error("a number is too long");
}
inline std::vector<field> fields_of(std::string_view from) {
    std::vector<field> all;
    while (!from.empty()) {
        const std::uint64_t key = read_varint(from);
        field one{static_cast<unsigned>(key >> 3), static_cast<unsigned>(key & 7)};
        const auto take = [&](std::size_t size) {
            if (from.size() < size) throw std::runtime_error("a field ends early");
            one.bytes = from.substr(0, size);
            from.remove_prefix(size);
        };
        if (one.type == 0) one.whole = read_varint(from);
        else if (one.type == 2) take(static_cast<std::size_t>(read_varint(from)));
        else if (one.type == 1 || one.type == 5) {
            take(one.type == 1 ? 8 : 4);
            for (std::size_t at = one.bytes.size(); at-- > 0;) one.whole = one.whole << 8 | static_cast<unsigned char>(one.bytes[at]);
        } else throw std::runtime_error("no such wire type");
        all.push_back(one);
    }
    return all;
}

struct span {
    std::string trace, id, parent, name, service;
    std::uint64_t kind = 0, began = 0, ended = 0, status = 0, flags = 0, lost = 0;
    std::map<std::string, std::string> facts; // A number and a bool as text, each with its kind before it: `int 200`.
    std::string operator[](const std::string& fact) const {
        const auto found = facts.find(fact);
        return found == facts.end() ? "(absent)" : found->second;
    }
};
inline std::string hex(std::string_view bytes) {
    std::string out;
    for (const char one : bytes) out += "0123456789abcdef"[static_cast<unsigned char>(one) >> 4], out += "0123456789abcdef"[static_cast<unsigned char>(one) & 15];
    return out;
}
inline std::pair<std::string, std::string> fact_of(std::string_view from) {
    std::pair<std::string, std::string> out;
    for (const field& one : fields_of(from)) {
        if (one.number == 1) out.first = one.bytes;
        if (one.number != 2) continue;
        for (const field& value : fields_of(one.bytes)) {
            if (value.number == 1) out.second = value.bytes;
            if (value.number == 2) out.second = value.whole != 0 ? "bool true" : "bool false";
            if (value.number == 3) out.second = "int " + std::to_string(static_cast<std::int64_t>(value.whole));
            if (value.number == 4) out.second = "double " + std::to_string(std::bit_cast<double>(value.whole));
        }
    }
    return out;
}
inline std::vector<span> spans_of(std::string_view message, std::map<std::string, std::string>* resource = nullptr) {
    std::vector<span> all;
    for (const field& group : fields_of(message)) {
        std::string service;
        for (const field& part : fields_of(group.bytes)) {
            if (part.number == 1)
                for (const field& fact : fields_of(part.bytes)) {
                    const auto [name, value] = fact_of(fact.bytes);
                    if (name == "service.name") service = value;
                    if (resource != nullptr) (*resource)[name] = value;
                }
            if (part.number != 2) continue;
            for (const field& one : fields_of(part.bytes)) {
                if (one.number != 2) continue;
                span made;
                made.service = service;
                for (const field& of : fields_of(one.bytes)) {
                    if (of.number == 1) made.trace = hex(of.bytes);
                    if (of.number == 2) made.id = hex(of.bytes);
                    if (of.number == 4) made.parent = hex(of.bytes);
                    if (of.number == 5) made.name = of.bytes;
                    if (of.number == 6) made.kind = of.whole;
                    if (of.number == 7) made.began = of.whole;
                    if (of.number == 8) made.ended = of.whole;
                    if (of.number == 9) made.facts.insert(fact_of(of.bytes));
                    if (of.number == 10) made.lost = of.whole;
                    if (of.number == 15)
                        for (const field& status : fields_of(of.bytes))
                            if (status.number == 3) made.status = status.whole;
                    if (of.number == 16) made.flags = of.whole;
                }
                all.push_back(std::move(made));
            }
        }
    }
    return all;
}

// ---- The server. One connection at a time, like one batch at a time.
class collector {
public:
    // What it does with a request: the bytes that it sends back. Empty: it closes. `hangs()` never returns to the sender.
    using answers = std::function<std::string(int number)>;
    static std::string status(int code) { return "HTTP/1.1 " + std::to_string(code) + " x\r\ncontent-length: 0\r\n\r\n"; }

    collector() : collector(answers([](int) { return collector::status(200); })) {}
    explicit collector(answers with) : with_(std::move(with)), listener_(io_, {asio::ip::make_address("127.0.0.1"), 0}) {
        port = listener_.local_endpoint().port();
        thread_ = std::thread([this] { serve(); });
    }
    ~collector() {
        closing_ = true;
        try {
            asio::ip::tcp::socket wake(io_);
            wake.connect({asio::ip::make_address("127.0.0.1"), static_cast<unsigned short>(port)});
        } catch (const std::exception&) {}
        thread_.join();
    }
    collector(const collector&) = delete;
    collector& operator=(const collector&) = delete;

    std::string address() const { return "http://127.0.0.1:" + std::to_string(port); }
    void hang() const { // For an answer that never comes.
        while (!closing_) std::this_thread::sleep_for(std::chrono::milliseconds{5});
    }
    static constexpr std::string_view endless = "endless"; // For an answer that never ends.
    std::vector<span> spans() const { // Of every message that got a 200.
        const std::lock_guard lock(mutex_);
        return spans_;
    }
    std::vector<std::string> heads() const {
        const std::lock_guard lock(mutex_);
        return heads_;
    }
    std::map<std::string, std::string> resource() const {
        const std::lock_guard lock(mutex_);
        return resource_;
    }
    std::string everything() const { // Each byte that arrived.
        const std::lock_guard lock(mutex_);
        return all_;
    }
    // The spans, as soon as there are so many, or after ten seconds.
    std::vector<span> wait_for(std::size_t count) const {
        for (int turn = 0; turn < 2000 && spans().size() < count; ++turn) std::this_thread::sleep_for(std::chrono::milliseconds{5});
        return spans();
    }
    int port = 0;
    std::atomic<int> asked{0};
    std::string fault; // What it could not read.

private:
    void serve() {
        for (;;) {
            asio::error_code failed;
            asio::ip::tcp::socket socket(io_);
            listener_.accept(socket, failed);
            if (closing_ || failed) return;
            try {
                std::string text;
                const std::size_t end = asio::read_until(socket, asio::dynamic_buffer(text), "\r\n\r\n");
                const std::string head = text.substr(0, end);
                const std::size_t at = head.find("content-length: ");
                const std::size_t size = at == std::string::npos ? 0 : static_cast<std::size_t>(std::strtoul(head.c_str() + at + 16, nullptr, 10));
                std::string body = text.substr(end);
                const std::size_t came = body.size();
                body.resize(size);
                if (came < size) asio::read(socket, asio::buffer(body.data() + came, size - came));
                const std::string says = with_(++asked);
                {
                    const std::lock_guard lock(mutex_);
                    heads_.push_back(head);
                    all_ += head + body;
                    if (says.starts_with("HTTP/1.1 200")) {
                        for (span& one : spans_of(body, &resource_)) spans_.push_back(std::move(one));
                    }
                }
                if (says != endless) asio::write(socket, asio::buffer(says));
                else
                    for (const std::string more(1000, 'x'); !closing_;) asio::write(socket, asio::buffer(more));
            } catch (const std::exception& wrong) {
                const std::lock_guard lock(mutex_);
                fault = wrong.what();
            }
        }
    }
    answers with_;
    asio::io_context io_;
    asio::ip::tcp::acceptor listener_;
    std::atomic<bool> closing_{false};
    mutable std::mutex mutex_;
    std::vector<span> spans_;
    std::vector<std::string> heads_;
    std::map<std::string, std::string> resource_;
    std::string all_;
    std::thread thread_;
};

} // namespace fake
