// jumper-http: one HTTP request and its response, the client that calls another service, and the server that the web
// starter adds. One include for the module. It speaks HTTP/1.1 over TCP. HTTP/2 and TLS are not in 0.1.
// The server and the client both read what a stranger sends. Contracts: CTX-03, CTX-05, WEB-06, WEB-07, WEB-10, the
// request-smuggling half of WEB-08, APP-01 to APP-03, and the port of TST-01. Records: D-63, D-64, D-66, D-87.
//
//     class Prices {                                                       // plain code: the default
//     public:
//         explicit Prices(jumper::HttpClient& http) : http_(http) {}       // app.add<Prices>(jumper::deps<jumper::HttpClient>{});
//         std::optional<int> cents(const std::string& sku) {
//             const jumper::Response reply = http_.get("http://prices:8080/cents/" + jumper::url_encoded(sku));
//             if (reply.status() == 404) return std::nullopt;              // a status is a value: the caller decides
//             return jumper::from_json<Price>(reply.body()).value().cents;
//         }
//     };
//     int main(int argc, char** argv) { return jumper::run(argc, argv, jumper::starters::async, jumper::starters::http_client, pricing); }
//
// In this file, in this order: `url_encoded`, `Request`, `Response`, `HttpClient`, `AwaitingHttpClient`, `HttpServer`, the
// starter, the codes.
//
// The client, in both forms:
//   - It sends the trace of the work that calls it, as the `traceparent` header of W3C Trace Context.
//   - A call takes at most `jumper.http.client.timeout`, 10s, from the first step to the last byte of the answer, on the
//     clock of the application. When that limit ends the call, it throws jumper::DeadlineExceeded. When the work has a
//     nearer limit of its own, the call ends with that one, as every wait does: with jumper::Cancelled.
//     A call for work that has no time left, or that was asked to end, sends nothing and ends with jumper::Cancelled.
//   - Every status is an answer, also 404 and 500: `Response::status()` says which. It follows no redirect.
//   - It sends each request once, on a connection of its own and with `connection: close`, and closes that connection
//     after the answer. A body goes with its `content-length`, never in chunks. A call that failed is never repeated,
//     so a POST never arrives twice. A call that ends early resets its connection, so the called service learns it at
//     once.
//   - It reads an answer by the server's rules: the line ends of S1, S2 (without the `host` rule), S3 and S4, and its
//     header lines may take `jumper.http.client.max-response-header-size`, 8KB. The first line is `HTTP/1.1` or `HTTP/1.0`,
//     one space and a status of three digits, with a space or the end of the line after it. The rest of that line is
//     dropped. An answer with a status below 200 is skipped. An answer to HEAD, and an answer with the status 204 or
//     304, has no body, whatever its header lines say. Those lines must still pass S2 and S3. Any other answer with
//     neither length header ends with its connection.
//   - A call that gets no answer throws jumper::Error with JUMPER-HTTP-0001: the name has no address, nothing listens,
//     the connection broke, or the answer breaks those rules, ends before its length, or is larger than
//     `jumper.http.client.max-response-size`, 10MB. The fault names the host and the port. It never holds the path, the
//     query or a header, which may carry a secret.
//   - 0.1 calls `http://` addresses. An `https://` address throws jumper::Error with JUMPER-HTTP-0002.
//
// The server. It reads what anybody sends, so each rule here is a refusal or a limit. What the rules S1 to S7 and the
// limits L1, L2, L4 and L8 refuse is refused before any code of the application runs. There is one exception: L8 counts
// the items of a list when the library reads a body for a handler, which is after the middleware. The server answers
// once, with a problem, as <jumper/web/web.hpp> describes it. Then it closes its sending side, drops what still arrives
// for at most 2 seconds, and closes the connection: the client can read the refusal, and nothing after the refused
// request is read as a second one:
//   S1. The first line is `METHOD target HTTP/1.1` or `HTTP/1.0`, with one space between the parts, and the target begins
//       with `/`: an address in full, `GET http://host/path`, and `*` are refused. A line ends with CR LF. A lone CR,
//       a lone LF and a NUL are refused anywhere before the body. Each of these: 400. Another version: 505. One
//       empty line before the first line is skipped.
//   S2. A header line is `name: value`. A name that is no token, white space before the colon, a line that begins
//       with white space, and a value with a control character other than a tab are refused: 400. More than one
//       `host` line, HTTP/1.1 without one, or a `host` value that is no host with an optional port: 400.
//   S3. `content-length` and `transfer-encoding` together: 400. More than one `content-length` line, or a value that is
//       not one or more digits: 400. A length too large for 64 bits is over limit L2. More than one
//       `transfer-encoding` line: 400. A `transfer-encoding` whose last coding is not `chunked`, in small or capital
//       letters, or any in HTTP/1.0: 400. Another coding before `chunked`: 501. A request with neither header has no body.
//   S4. In a chunked body, a size line is 1 to 16 hexadecimal digits and CR LF, and nothing else: an extension after
//       the digits is refused, and so is a chunk without CR LF after its bytes: 400. The header lines after the last
//       chunk follow S1 and S2, count for limit L1 together with the lines before the body, and are dropped.
//   S5. The target holds only the characters that RFC 3986 allows in a path and a query: a `#`, a space and a byte
//       above 0x7E are refused. In the path, each `%XX` is decoded once. Also refused: a `%` without two hexadecimal
//       digits; `%2F` and `%5C`; a `;` and a backslash as they stand; and, after decoding, a NUL, another control
//       character, and bytes that are no UTF-8. Each of these: 400. `%3B` is the letter `;` in a value, and never the
//       start of anything. A path that has, after decoding, a part that is `.` or `..`, or an empty part, matches no
//       route: 404.
//   S6. In the query, these are refused with 400: a `%` without two hexadecimal digits, and, after decoding, a NUL,
//       another control character, also a line break, and bytes that are no UTF-8.
//   S7. `expect: 100-continue`: when the header lines pass these rules, and a `content-length` passes L2 and fits in
//       what L8 has left at that moment, the server sends `100 Continue` and then reads the body. Any other `expect`:
//       417. In an HTTP/1.0 request `expect` is ignored. The value is compared in small or capital letters.
//   L1. `server.max-http-request-header-size`, 8KB: the first line and every header line of one request, with their
//       line ends. One byte more: 400, or 414 when the first line alone is over.
//   L2. `server.max-request-body-size`, 1MB: the body, after the chunks are joined. One byte more: 413. When
//       `content-length` already says so, the server answers before it reads the body.
//   L3. `server.max-json-nesting`, 1000, and `server.max-json-list-items`, 10000: for a body that the library reads
//       for a handler, when it reads it, which is after the middleware. One more of either: 400. A handler that calls
//       `jumper::from_json` itself passes its own `jumper::JsonLimits`, which has the same two numbers unless it says
//       otherwise.
//   L4. `server.header-timeout`, 10s: from the first byte of a request to the end of its header lines. `server.body-timeout`,
//       30s: from there to the last byte of the body. Over either: 408.
//   L5. `server.request-timeout`, 30s: from the last byte of the request to the answer of the application. When it is over,
//       the work of the request is cancelled: its next wait ends with jumper::Cancelled, and the server logs a warning
//       with the route. An answer that the application still gives is sent, and so is the answer for a failure of its
//       own. Otherwise the answer is 503, sent when that work has ended. Nothing can interrupt plain code: a plain
//       handler that never waits runs to its end, and its answer is sent then. Until then its connection stays open,
//       and counts for L7. It reads `jumper::Context::current().time_left()`, or calls `check()` there, to give up.
//   L6. `server.idle-timeout`, 60s: a connection without a request in flight. `server.answer-timeout`, 60s: from the
//       first byte of an answer to its last, so a client that reads slowly cannot hold a connection. Over either, the
//       server closes the connection.
//   L7. `server.max-connections`, 8192: open connections. One more stays in the queue of the system, and is accepted
//       when another one closes. Each connection may hold one body of L2 before any login runs, and L8 limits those
//       bodies together.
//   L8. `server.max-total-request-body-size`, 8MB: the bodies of all requests that the server holds at one moment,
//       together, in bytes after the chunks are joined. A body counts byte by byte as it arrives, with a
//       `content-length` or in chunks. A chunk counts by the bytes that it carries, and not by its size line. Each item
//       of a list that the library reads for a handler (L3) counts 64 bytes more: an item is kept with the size of its
//       type, whatever the body gave for it. All of this counts until the work of the request has ended and the server
//       has let go of the body. So it still counts after the client hung up, while a plain handler runs on, and it no
//       longer counts while a client reads the answer. What does not fit in what is left: 503, with `retry-after: 1`.
//       The server answers before it reads a body whose `content-length` is larger than what is left at that moment. L2
//       is looked at first, so a body over both limits gets 413. The request is sound and the server is full, so a
//       client may send it again. The 503 of L5 has no `retry-after`: its work may have been done. A request without a
//       body always fits. The server logs a warning with JUMPER-HTTP-0005 when it begins to refuse, and then at most
//       one every 10 seconds. A value smaller than L2 is refused at the start. What the limit does not do: a caller who
//       sends 8MB, and holds back the last byte of each body, keeps the limit full for `server.body-timeout`. In that
//       time every other body is refused, also one that was let in and is half read. And the limit counts the bodies,
//       and not the copies that a program makes of them: a text that goes from a body into a field and on to a database
//       is held several times while its handler runs.
//   The time limits run on the clock of the application. A setting of 0 for a limit is refused at the start: no limit
//   can be switched off, and each can be made larger.
//
// The server also does this, with no code of the application:
//   - `server.port`, 8080, and `server.address`, every address. The port 0 is a free port, which `HttpServer::port()`
//     tells. The port opens in the phase `serving`, when the start functions of every earlier phase have returned.
//     So no request arrives before the startup tasks of the application are done. A port that cannot be opened fails
//     the start with JUMPER-HTTP-0003.
//   - One task serves each connection, one request at a time. After an answer the connection stays open, unless the
//     request said `connection: close`, or was HTTP/1.0 without `connection: keep-alive`. Then the server closes as it
//     does after a refusal: its sending side first.
//   - A client that is gone: the work of its request is cancelled, and no answer is sent. The client is gone when the
//     system reports a reset, when a write fails, and when the client ends its side of the connection. So a client
//     that closes its sending side before it has read its answer gets none: `printf ... | nc host 80` is one.
//     The server sees that end only when it has read up to it, and while a request is in flight it reads no further
//     than the first byte of a next one. An empty line after a request is not that byte. So of several requests that
//     were sent before the end, each is answered but the last.
//   - `server.trusted-proxies`, empty: addresses and networks, such as `10.0.0.0/8`. An entry that is neither fails
//     the start. Only when the other end of the connection is in this list, `Request::client_address()` is the last
//     address of `x-forwarded-for` that is not in the list, or the first one when all are. The header is read from its
//     end. An entry counts when it is one IPv4 or IPv6 address, also with a port, which is dropped: `203.0.113.7:4711`,
//     `[2001:db8::1]:4711`. An entry that is none ends the reading: the address is then the last one that was read, or
//     the other end of the connection. `::ffff:10.0.0.1` is compared, and shown, as `10.0.0.1`.
//     `Request::scheme()` is then `https` when `x-forwarded-proto` is exactly `https`, and `http` otherwise.
//     From everybody else both headers change nothing. The `forwarded` header is never used. List only proxies that
//     write both headers themselves: a proxy that passes on what its client sent lends its trust to it.
//   - At a stop it closes the port, and closes every connection without a request in flight: one that waits for a
//     request, and one whose request has not arrived whole. It lets the requests in flight finish. Its time is what is
//     left of `jumper.stop.timeout`. One second before that time is over, it cancels the requests that still run, and
//     with less than a second it cancels them at once. A request cancelled by the stop is answered as in L5. Half a
//     second before that time is over, and at once when less is left, the server closes every connection that is left,
//     also one whose answer is not yet written to its end. Its stop function then returns, unless a handler still runs
//     that nothing can interrupt. So a client that reads slowly never costs a later component its stop function. An
//     answer during the stop says `connection: close`.
#pragma once

#include <jumper/async/async.hpp>
#include <jumper/base/error.hpp>
#include <jumper/container/container.hpp>
#include <jumper/json/json.hpp>

#include <exception>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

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
struct request_state; // What a request and a response are made from. Only the library sees inside.
struct response_state;
struct client_state;
struct server_state;
void http_client_parts(StarterRegistry& starter);
} // namespace detail

/// A value as one part of a path, or as one value of a query: every byte that is not a letter, a digit, `-`, `.`, `_`
/// or `~` becomes `%XX`. Use it for every value that goes into an address. Without it, a value with `/` or `?` in it
/// reaches another path of the called service than the one that was written. A value that is `.` or `..` stays as it
/// is, because no escape makes it safe: `jumper::Request` refuses an address with such a part.
///
///     http_.get("http://prices:8080/prices/" + jumper::url_encoded(sku) + "?currency=" + jumper::url_encoded(currency));
[[nodiscard]] std::string url_encoded(std::string_view value);

/// One HTTP request: what the server received, or what a client sends. It is a value that never changes: `with_header`
/// and `with_body` give a new one. A copy is cheap, so an awaiting function takes it by value.
///
///     const jumper::Request request = jumper::Request{"POST", "http://prices:8080/quotes"}.with_json(quote);
class [[nodiscard("jumper: with_header and with_body give a new Request and change nothing. Write request = request.with_header(...)")]] Request {
public:
    /// For a call to another service. `method` is a token in capitals. `url` is `http://host:port/path?query`, as it is
    /// sent, with every value in it through `jumper::url_encoded`. These throw jumper::Error with JUMPER-HTTP-0004:
    /// a method that is no token, and `CONNECT`, which asks for a tunnel; an address that is no such address, or that
    /// holds a space, a control character, a backslash, a byte above 0x7E, a `#`, or an `@` before the path; and a
    /// path with a part that is `.` or `..`, also written with `%2E`.
    Request(std::string_view method, std::string_view url);

    /// `GET`, as it was sent.
    std::string method() const;
    /// The path without the query, decoded by rule S5: `/orders/7`.
    std::string path() const;
    /// The value of a query parameter, decoded, with `+` as a space. Nothing when the name is not there. `?a=&b` gives
    /// an empty text for `a` and for `b`. When the name comes several times, the values are joined with `,`.
    /// A handler takes typed values with `jumper::Query<T>`.
    std::optional<std::string> query(std::string_view name) const;
    /// A header, by its name in small or capital letters. Several lines of one name are joined with `, `.
    std::optional<std::string> header(std::string_view name) const;
    /// The body as bytes. On a temporary it returns the text itself and no reference.
    const std::string& body() const& noexcept;
    std::string body() &&;

    /// Who sent the request: the address of the other end of the connection, unless that end is a trusted proxy
    /// (see `server.trusted-proxies` at the top). IPv4 as `203.0.113.7`, IPv6 in the short form of RFC 5952, and no port. Empty for a
    /// request that a client builds.
    std::string client_address() const;
    /// `http`, unless a trusted proxy says `https`.
    std::string scheme() const;

    /// A copy with this header, in place of every line of that name: 0.1 sends no name twice. It throws jumper::Error
    /// with JUMPER-HTTP-0004 for a name that is no token, and for a value with a control character other than a
    /// tab: a value from outside can then never add a line of its own. The same holds for `content-length`, `transfer-encoding`,
    /// `connection` and `host`, which the library writes itself.
    Request with_header(std::string_view name, std::string_view value) const;
    /// A copy with this body and its `content-type`.
    Request with_body(std::string body, std::string_view content_type) const;
    /// A copy with the value as JSON (`jumper::to_json`), and `content-type: application/json`. A field marked
    /// `secret` goes out as `"******"`.
    template <class T> Request with_json(const T& value, detail::list_mark mark = detail::json_mark<T>()) const {
        return with_body(to_json(value, mark), "application/json");
    }

    explicit Request(std::shared_ptr<const detail::request_state> state) noexcept : state_(std::move(state)) {} // For the library.
    const std::shared_ptr<const detail::request_state>& state() const noexcept { return state_; }             // For the library.

private:
    std::shared_ptr<const detail::request_state> state_;
};

/// One HTTP response: what a handler or a middleware returns, and what a client receives. It is a value that never
/// changes, and a copy is cheap.
///
///     return jumper::Response{201}.with_header("location", "/orders/7").with_json(order);
class [[nodiscard("jumper: this Response is dropped. After a call, read its status(). with_header and with_body give a new Response and change "
                  "nothing: write answer = answer.with_header(...)")]] Response {
public:
    /// An answer without a body. A status below 200 or above 599 throws jumper::Error with JUMPER-HTTP-0004.
    explicit Response(int status = 200);
    // Not offered: a task as an answer. Without this sentence, `co_return next(...)` fails deep inside the task.
    template <class T> Response(const Task<T>&) {
        static_assert(detail::never<T>, "jumper: a jumper::Task is no answer yet. Write co_await before it: co_return co_await next(std::move(request))");
    }

    int status() const noexcept;
    /// A header, by its name in small or capital letters. Several lines of one name are joined with `, `.
    std::optional<std::string> header(std::string_view name) const;
    /// The body as bytes. On a temporary it returns the text itself and no reference.
    const std::string& body() const& noexcept;
    std::string body() &&;

    /// As `Request::with_header`: a new value, and the same refusals. The server writes `content-length` and
    /// `connection` itself, and `date` when the response has none. Each new value keeps the `failure()` of this one.
    /// For the status 204, 205 or 304, and for a HEAD request, the server sends the headers and no body, whatever is
    /// set, for 204 no `content-length`, and for 205 always `content-length: 0`.
    Response with_header(std::string_view name, std::string_view value) const;
    Response with_body(std::string body, std::string_view content_type) const;
    template <class T> Response with_json(const T& value, detail::list_mark mark = detail::json_mark<T>()) const {
        return with_body(to_json(value, mark), "application/json");
    }

    /// Why the application failed, for a middleware: the exception that a handler or a middleware threw, the error of
    /// the failed jumper::Result that a handler returned, or the `jumper::Problem` that became this answer. Null for
    /// a `jumper::Response` that the handler made itself, also one with a status such as 404: it does not say "the
    /// status is an error". Null for every answer that a client received. The response itself is the one that the
    /// server sends for that failure: see `jumper::Problem` in <jumper/web/web.hpp>.
    std::exception_ptr failure() const noexcept;

    explicit Response(std::shared_ptr<const detail::response_state> state) noexcept : state_(std::move(state)) {} // For the library.
    const std::shared_ptr<const detail::response_state>& state() const noexcept { return state_; }              // For the library.

private:
    std::shared_ptr<const detail::response_state> state_;
};

/// A component of the client starter: calls another service from plain code. The rules are at the top of this file.
/// Every call is safe from any thread, with two exceptions, which are those of every plain wait for an event loop.
/// On an event loop it throws jumper::Error with JUMPER-ASYNC-0001: an awaiting function takes a
/// `jumper::AwaitingHttpClient&`. Inside `jumper::blocking` it throws JUMPER-ASYNC-0002: await the awaiting client
/// before or after that call.
class HttpClient final {
public:
    /// Sends the request, waits for the whole answer on this thread, and returns it.
    [[nodiscard("jumper: every status is an answer, also 404 and 500. Read status() of what the call returns")]] Response send(Request request);
    /// `send(jumper::Request{"GET", url})`.
    [[nodiscard("jumper: every status is an answer, also 404 and 500. Read status() of what the call returns")]] Response get(std::string_view url) {
        return send(Request{"GET", url});
    }

    explicit HttpClient(detail::client_state& state) noexcept : state_(&state) {} // For the library.
    HttpClient(const HttpClient&) = delete;
    HttpClient& operator=(const HttpClient&) = delete;

private:
    detail::client_state* state_;
};

/// The same client for awaiting functions: the same calls, and each gives a task. Read the status of what the task
/// gives: not every compiler warns when the answer of `co_await http_.get(...)` is dropped.
///
///     const jumper::Response reply = co_await http_.get("http://prices:8080/cents/" + jumper::url_encoded(sku));
class AwaitingHttpClient final {
public:
    Task<Response> send(Request request);
    Task<Response> get(std::string url) { return send(Request{"GET", url}); }

    explicit AwaitingHttpClient(detail::client_state& state) noexcept : state_(&state) {} // For the library.
    AwaitingHttpClient(const AwaitingHttpClient&) = delete;
    AwaitingHttpClient& operator=(const AwaitingHttpClient&) = delete;

private:
    detail::client_state* state_;
};

/// A component of the web starter: the server of the application. A test asks it where the application listens.
/// The rules of the server are at the top of this file. Both calls are safe from any thread.
class HttpServer final {
public:
    /// The port on which the server listens. 0 before the phase `serving` has started, and after the stop.
    int port() const noexcept;
    /// `http://<address>:<port>`, for a client in the same process: the address of `server.address`, or `127.0.0.1`
    /// when the server listens on every address. Empty when `port()` is 0. It is not the address that others use.
    ///
    ///     jumper::Application app{jumper::Config::of({{"server.port", "0"}}), jumper::starters::async, jumper::starters::web,
    ///                             jumper::starters::http_client, orders, api};
    ///     app.replace<shop::Store>(fake);                                  // <jumper/app/app.hpp>
    ///     app.start();
    ///     const jumper::Response answer = app.component<jumper::HttpClient>().get(app.component<jumper::HttpServer>().url() + "/orders/7");
    std::string url() const;

    explicit HttpServer(detail::server_state& state) noexcept : state_(&state) {} // For the library.
    HttpServer(const HttpServer&) = delete;
    HttpServer& operator=(const HttpServer&) = delete;

private:
    detail::server_state* state_;
};

namespace starters {
/// The client starter: `jumper::HttpClient` and `jumper::AwaitingHttpClient`. It needs `jumper::starters::async`.
/// The server comes with `jumper::starters::web`, in <jumper/web/web.hpp>.
inline constexpr Starter http_client{"http-client", detail::http_client_parts};
} // namespace starters

namespace codes {
/// A call got no answer. Details: `host`, `port`, and `stage`: `address` (the name has none), `connect`, `send`,
/// `receive` (the connection broke), `answer` (it is no HTTP) or `size` (it is too large).
inline constexpr Code call_failed{"JUMPER-HTTP-0001"};
/// An `https://` address. Details: `host`.
inline constexpr Code no_tls_yet{"JUMPER-HTTP-0002"};
/// The server cannot open its port. Details: `address`, `port`, and `said` (what the system answered).
inline constexpr Code cannot_listen{"JUMPER-HTTP-0003"};
/// A request or a response that cannot be sent as written: a method or an address that `jumper::Request` refuses, a
/// status outside 200 to 599, a header name that is no token, a header value with a control character, or a header
/// that the library writes itself. Details: `what` (`method`, `url`, `status` or `header`), and `name` for a header.
/// Never the value.
inline constexpr Code cannot_be_sent{"JUMPER-HTTP-0004"};
/// The bodies of the requests together are over `server.max-total-request-body-size`, and the server answers 503 to
/// what does not fit. It is a warning in the log, and no call throws it. Details: `limit`, `held` (what the server
/// counted at that moment, in bytes) and `refused` (the requests that it refused since the line before).
inline constexpr Code bodies_over_limit{"JUMPER-HTTP-0005"};
} // namespace codes

} // namespace jumper

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
