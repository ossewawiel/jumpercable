#include "http/src/reader.hpp"

#include "check.hpp"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace {
using jumper::detail::request_limits;
using jumper::detail::request_reader;

struct outcome {
    int status = 0; // 0: complete. -1: more is wanted.
    std::string method, path, query, body, instance;
    std::size_t used = 0;
    bool keep = false, can_match = true;
    std::vector<std::string> lines;
    friend bool operator==(const outcome&, const outcome&) = default;
};
outcome read(std::string_view bytes, std::size_t step, request_limits limits = {}) {
    request_reader reader(limits);
    outcome out;
    while (out.used < bytes.size() && !reader.done()) {
        const std::string_view piece = bytes.substr(out.used, step);
        const std::unique_ptr<char[]> exact(new char[piece.size()]); // No byte behind it, so a read too far is seen.
        std::copy(piece.begin(), piece.end(), exact.get());
        out.used += reader.feed({exact.get(), piece.size()});
    }
    out.status = !reader.done() ? -1 : reader.why().status;
    if (reader.begun()) out.instance = reader.instance();
    if (out.status != 0) return out;
    out.keep = reader.keeps_open();
    const auto made = reader.take();
    out.method = made->text(made->method);
    out.path = made->path;
    out.can_match = made->path_can_match;
    out.query = made->text(made->raw_query);
    out.body = made->body;
    for (const auto& line : made->lines) out.lines.push_back(std::string(made->text(line.name)) + "=" + std::string(made->text(line.value)));
    return out;
}
// The same result for every way to cut the bytes.
outcome result_of(std::string_view bytes, request_limits limits = {}) {
    const outcome whole = read(bytes, bytes.size() + 1, limits);
    for (const std::size_t step : {1u, 2u, 3u, 7u, 16u}) {
        const outcome cut = read(bytes, step, limits);
        if (cut == whole) continue;
        std::printf("    in pieces of %zu: %d, not %d, for %s\n", step, cut.status, whole.status, std::string(bytes.substr(0, 200)).c_str());
        CHECK(cut == whole);
    }
    return whole;
}
int status_of(std::string_view bytes, request_limits limits = {}) { return result_of(bytes, limits).status; }
std::string with(std::string_view lines) { return "GET / HTTP/1.1\r\nhost: a\r\n" + std::string(lines) + "\r\n"; }
std::string get(std::string_view target) { return "GET " + std::string(target) + " HTTP/1.1\r\nhost: a\r\n\r\n"; }

void good_requests() {
    const std::string first = "POST /orders/%C3%A9%20b?a=1&b=%2B;c HTTP/1.1\r\nHost: shop:8080\r\nX-One:  two words\t\r\ncontent-length: 5\r\n\r\nhello";
    const outcome one = result_of(first + "GET / HTTP/1.1\r\n");
    CHECK_EQ(one.status, 0);
    CHECK_EQ(one.used, first.size());
    CHECK_EQ(one.method, "POST");
    CHECK_EQ(one.path, "/orders/\xC3\xA9 b");
    CHECK_EQ(one.query, "a=1&b=%2B;c");
    CHECK_EQ(one.instance, "/orders/%C3%A9%20b");
    CHECK_EQ(one.body, "hello");
    CHECK_EQ(one.lines.at(1), "X-One=two words");
    CHECK(one.keep && one.can_match);
    const outcome chunks = result_of("PUT /x HTTP/1.1\r\nhost: a\r\ntransfer-encoding: Chunked\r\n\r\n4\r\nWiki\r\n00a\r\n0123456789\r\n0\r\nx: y\r\n\r\nrest");
    CHECK_EQ(chunks.body, "Wiki0123456789");
    CHECK_EQ(chunks.lines.size(), 2u); // The lines after the last chunk are dropped.
    CHECK_EQ(result_of("\r\nGET / HTTP/1.1\r\nhost: a\r\n\r\n").status, 0);
    CHECK_EQ(result_of("BREW / HTTP/1.1\r\nhost: [::1]:80\r\n\r\n").method, "BREW");
}

void who_keeps_the_connection() {
    CHECK(result_of(with("")).keep);
    CHECK(!result_of(with("connection: x, Close\r\n")).keep);
    CHECK(!result_of("GET / HTTP/1.0\r\n\r\n").keep);
    CHECK(result_of("GET / HTTP/1.0\r\nconnection: keep-alive\r\n\r\n").keep);
}

void first_lines() {
    for (const std::string_view line : {"GET  / HTTP/1.1", " GET / HTTP/1.1", "GET / HTTP/1.1 ", "GET /", "GET", "GET / HTTP/11", "GET / http/1.1", "GET / HTTP/1.1x", "G(T / HTTP/1.1", " / HTTP/1.1", "GET /a b HTTP/1.1",
                                        "GET http://a/ HTTP/1.1", "OPTIONS * HTTP/1.1", "GET x HTTP/1.1", "GET\t/ HTTP/1.1"})
        CHECK_EQ(status_of(std::string(line) + "\r\nhost: a\r\n\r\n"), 400);
    CHECK_EQ(status_of("GET / HTTP/2.0\r\n"), 505);
    CHECK_EQ(status_of("GET / HTTP/1.2\r\n"), 505);
    CHECK_EQ(status_of("\r\n\r\n"), 400);                                  // One empty line is skipped, and no second one.
    CHECK_EQ(status_of("GET / HTTP/1.1\nhost: a\n\n"), 400);              // A lone LF.
    CHECK_EQ(status_of("GET / HTTP/1.1\rhost: a\r\n\r\n"), 400);          // A lone CR.
    CHECK_EQ(status_of("\nGET / HTTP/1.1\r\n"), 400);
    CHECK_EQ(status_of(std::string_view("GET /\0 HTTP/1.1\r\n", 17)), 400); // It is refused at once: the rest never matters.
    CHECK_EQ(status_of("GET / HTTP/1.1\r"), -1);
}

void header_lines() {
    for (const std::string_view line : {"x : y\r\n", " x: y\r\n", "x\r\n", ": y\r\n", "x: a\r\n b\r\n", "x: a\r\n\tb\r\n", "x: a\x01\r\n", "x: a\x7F\r\n", "x y: z\r\n", "x: a\rb\r\n", "x: a\nb: c\r\n", "host: b\r\n", "Host: a\r\n"})
        CHECK_EQ(status_of(with(line)), 400);
    CHECK_EQ(status_of(with("x: a\tb\r\n")), 0);
    CHECK_EQ(status_of(with("x: \xC3\xA9\r\n")), 0);
    CHECK_EQ(status_of(with("x:\r\n")), 0);
    CHECK_EQ(status_of("GET / HTTP/1.1\r\n\r\n"), 400);
    CHECK_EQ(status_of("GET / HTTP/1.0\r\n\r\n"), 0);
    for (const std::string_view host : {"", "a b", "a/b", "a@b", "a:x", "a:65536", "[::1", "[]", "[zz]", "a:1:2", ":80", "a%4", "a,b c", "a\"b"})
        CHECK_EQ(status_of("GET / HTTP/1.0\r\nhost: " + std::string(host) + "\r\n\r\n"), 400);
    for (const std::string_view host : {"a:", "a:65535", "[2001:db8::1]:80", "a-b.c_d", "127.0.0.1:1"}) CHECK_EQ(status_of("GET / HTTP/1.1\r\nhost: " + std::string(host) + "\r\n\r\n"), 0);
}

// S3: where the body ends is never a guess.
void lengths() {
    CHECK_EQ(status_of(with("content-length: 0\r\ntransfer-encoding: chunked\r\n")), 400);
    CHECK_EQ(status_of(with("transfer-encoding: chunked\r\ncontent-length: 0\r\n")), 400);
    CHECK_EQ(status_of(with("content-length: 0\r\ncontent-length: 0\r\n")), 400);
    for (const std::string_view value : {"", "+1", "-1", "1 ", "0x1", "1,1", "1, 1", "1 1", "one", "1.0"})
        CHECK_EQ(status_of(with("content-length: " + std::string(value) + "\r\n")), value == "1 " ? -1 : 400); // White space around a value is none of it.
    CHECK_EQ(status_of(with("content-length: 1048577\r\n")), 413);
    CHECK_EQ(status_of(with("content-length: 18446744073709551615\r\n")), 413);
    CHECK_EQ(status_of(with("content-length: 18446744073709551616\r\n")), 413); // 0 in 64 bits.
    CHECK_EQ(status_of(with("content-length: 18446744073709551617\r\n")), 413);
    CHECK_EQ(status_of(with("content-length: 000000000000000000000000\r\n")), 0);
    CHECK_EQ(status_of(with("transfer-encoding: chunked\r\ntransfer-encoding: chunked\r\n")), 400);
    for (const std::string_view value : {"gzip", "chunked, gzip", "", "chunked,", "xchunked", "chunked chunked", "chunked, chunked", "\"chunked\"", "chunked;q=1"})
        CHECK_EQ(status_of(with("transfer-encoding: " + std::string(value) + "\r\n")), 400);
    CHECK_EQ(status_of(with("transfer-encoding: gzip, chunked\r\n")), 501);
    CHECK_EQ(status_of("GET / HTTP/1.0\r\ntransfer-encoding: chunked\r\n\r\n"), 400);
}

void chunks() {
    const auto body = [](std::string_view of) { return with("transfer-encoding: chunked\r\n") + std::string(of); };
    for (const std::string_view of : {"\r\n", "g\r\n", "1;a=b\r\nx\r\n", "1 \r\nx\r\n", " 1\r\nx\r\n", "+1\r\n", "0x1\r\n", "1\nx\r\n", "1\r\nxy\r\n", "1\r\nx\n", "1\r\nx\r0", "00000000000000001\r\n", "1\rx", "0\r\nx y\r\n\r\n", "0\r\n x: y\r\n\r\n",
                                      "0\r\n\n", "0\r\nx: a\x02\r\n\r\n", "-1\r\n"})
        CHECK_EQ(status_of(body(of)), 400);
    CHECK_EQ(status_of(body("ffffffffffffffff\r\n")), 413);
    CHECK_EQ(status_of(body("0000000000000001\r\nx\r\n0\r\n\r\n")), 0);
    CHECK_EQ(status_of(body("1\r\nx\r\n0\r\n")), -1);
}

void targets() {
    for (const std::string_view target : {"/a;b", "/a\\b", "/%", "/%4", "/%zz", "/%2F", "/%2f", "/%5C", "/%5c", "/%00", "/%0a", "/%7F", "/%1f", "/%ff", "/%C3", "/%ED%A0%80", "/#a", "/a?b#c", "/\xC3\xA9", "/a\"", "/<a>", "/{a}", "/a|b", "/a^b", "/`",
                                          "/?a=%", "/?a=%0A", "/?a=%00", "/?a=%FF", "/?a=[1]", "/?a=\"", "/?\xFF"}) {
        const outcome refused = result_of(get(target));
        CHECK_EQ(refused.status, 400);
        CHECK_EQ(refused.instance, "");
    }
    CHECK_EQ(result_of(get("/a%3Bb")).path, "/a;b");
    CHECK_EQ(result_of(get("/%2541")).path, "/%41"); // Decoded once.
    CHECK_EQ(status_of(get("/a?b=%2F%5C;c/?d")), 0);
    for (const std::string_view target : {"//", "/a//b", "/a/", "/.", "/..", "/a/../b", "/a/%2e%2E/b", "/a/%2e"}) CHECK(!result_of(get(target)).can_match);
    for (const std::string_view target : {"/", "/a/...", "/.a", "/a..b/c"}) CHECK(result_of(get(target)).can_match);
}

void expectations() {
    CHECK_EQ(status_of(with("expect: 200-ok\r\n")), 417);
    CHECK_EQ(status_of("GET / HTTP/1.0\r\nexpect: 200-ok\r\n\r\n"), 0);
    request_reader reader({});
    const std::string asks = with("expect: 100-Continue\r\ncontent-length: 1\r\n");
    reader.feed(asks);
    CHECK(!reader.done() && reader.take_continue() && !reader.take_continue());
}

void one_byte_over() {
    const std::string first = "GET / HTTP/1.1\r\n", host = "host: a\r\n"; // 16 and 9 bytes.
    CHECK_EQ(status_of(first + host + "\r\n", {25, 10}), 0);
    CHECK_EQ(status_of(first + host + "\r\n", {24, 10}), 400);
    CHECK_EQ(status_of(first + host + "\r\n", {16, 10}), 400);
    CHECK_EQ(status_of(first + host + "\r\n", {15, 10}), 414);
    CHECK_EQ(status_of(std::string(100000, 'A')), 414);
    CHECK_EQ(status_of(with(std::string(100000, 'a'))), 400);
    CHECK_EQ(status_of(with("content-length: 10\r\n") + "0123456789", {100, 10}), 0);
    CHECK_EQ(status_of(with("content-length: 11\r\n"), {100, 10}), 413);
    const std::string chunked = with("transfer-encoding: chunked\r\n");
    CHECK_EQ(status_of(chunked + "5\r\n01234\r\n5\r\n56789\r\n0\r\n\r\n", {100, 10}), 0);
    CHECK_EQ(status_of(chunked + "5\r\n01234\r\n6\r\n", {100, 10}), 413);
    const std::size_t head = chunked.size() - 2; // The lines after the last chunk count together with those before the body.
    CHECK_EQ(status_of(chunked + "0\r\nx: y\r\n\r\n", {head + 6, 10}), 0);
    CHECK_EQ(status_of(chunked + "0\r\nx: y\r\n\r\n", {head + 5, 10}), 400);
}

// A good request with one byte changed, dropped or doubled. However it is cut, the reader says the same, and it never
// takes bytes behind the end of the request. The sanitizers look at it.
void damaged_requests() {
    const std::string next = "GET /next HTTP/1.1\r\n";
    std::size_t complete = 0, all = 0;
    for (const std::string& good : {std::string("POST /a%20b?c=%2B HTTP/1.1\r\nHost: a:1\r\nContent-Length: 3\r\nConnection: close\r\n\r\nabc"),
                                    std::string("PUT /a HTTP/1.1\r\nHost: a\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n1\r\nd\r\n0\r\nx: y\r\n\r\n")}) {
        for (std::size_t at = 0; at < good.size(); ++at) {
            std::vector<std::string> texts = {good.substr(0, at) + good.substr(at + 1), good.substr(0, at) + good[at] + good.substr(at)};
            for (const char byte : std::string_view("\0\t\n\r \"%+,-./059:;?@Aaf\\\x7F\x80\xFF", 27)) {
                texts.push_back(good);
                texts.back()[at] = byte;
            }
            for (const std::string& text : texts) {
                const outcome one = result_of(text + next, {80, 20});
                ++all;
                complete += one.status == 0;
                CHECK(one.status != 0 || one.body.size() <= 20);
            }
        }
    }
    std::printf("     %zu of %zu damaged requests were still a request\n", complete, all);
}

} // namespace

int main(int argc, char** argv) {
    return check::run(argc, argv, {{"good_requests", good_requests}, {"who_keeps_the_connection", who_keeps_the_connection}, {"first_lines", first_lines}, {"header_lines", header_lines},
                                   {"lengths", lengths}, {"chunks", chunks}, {"targets", targets}, {"expectations", expectations}, {"one_byte_over", one_byte_over},
                                   {"damaged_requests", damaged_requests}});
}
