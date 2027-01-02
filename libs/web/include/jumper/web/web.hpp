// jumper-web: routes to the member functions of a component, with typed values, and errors as problem details.
// One include for the module. The values of a handler come from a stranger.
// Contracts: WEB-01 to WEB-06, WEB-11, CTX-02, CTX-06, ERR-01, TST-01. Records: D-58 to D-61, D-66.
//
//     #include <jumper/jumper.hpp>                                         // jumper::run, jumper::Application
//     #include <jumper/web/web.hpp>
//
//     struct NewOrder { std::string customer; std::vector<shop::Line> lines; };
//     constexpr auto describe(jumper::type<NewOrder>) {                    // the field list, in the namespace of the struct
//         using namespace jumper;
//         return fields(field<&NewOrder::customer>(not_blank), field<&NewOrder::lines>(not_empty));
//     }
//     class OrderApi {                                                     // plain code: the default
//     public:
//         explicit OrderApi(shop::Orders& orders) : orders_(orders) {}
//         std::optional<shop::Order> find(long long id) { return orders_.find(id); }     // 200 with JSON, or 404
//         jumper::Response place(NewOrder order) {                                       // the body, read and checked
//             const long long id = orders_.place(order.customer, std::move(order.lines));
//             return jumper::Response{201}.with_header("location", "/orders/" + std::to_string(id));
//         }
//     };
//     void api(jumper::Registry& app) {
//         app.add<OrderApi>(jumper::deps<shop::Orders>{});
//         jumper::routes(app, [](jumper::Routes<OrderApi>& r) {
//             r.route<"GET /orders/{id}">(&OrderApi::find);
//             r.route<"POST /orders">(&OrderApi::place);
//         });
//     }
//     int main(int argc, char** argv) { return jumper::run(argc, argv, jumper::starters::async, jumper::starters::web, orders, api); }
//
// In this file, in this order: `Problem`, `Query`, `Routes`, `routes`, `Next`, `Middleware`, the starter, the codes.
// A test of a route is seven lines: see `jumper::TestApplication` in <jumper/test/test.hpp>.
//
// What a handler takes. Each value is read before the handler runs, and a handler never sees a value that failed:
//   - A `std::string` or a whole number, for each parameter in braces of the route, in the order of the route. It is
//     the decoded part of the path. A number is written as digits, with `-` before them for a type with a sign, and
//     nothing else: `+7`, `7.0` and a space are faults, and so is a number that does not fit the type.
//     The compiler checks the count and the order, and not the names: two numbers in the wrong order compile.
//   - One struct with a field list, or a `std::vector` of one: the body, read as `jumper::from_json` reads it, with the
//     rules of the list. Such a route answers 415 unless the `content-type` of the request, before any `;` and in
//     small or capital letters, is `application/json` or ends in `+json`. A request without the header gets 415 too.
//   - `jumper::Query<T>`: the query, read into a struct with a field list. See `Query`.
//   - `jumper::Request`: the request itself, for a header or for a body that is no JSON.
//   - `jumper::Json`: a JSON body whose form no struct can give.
//   Every fault in the path, the query and the body of one request is found before the answer is sent: 400, as a
//   problem with one entry in `errors` for each field. The entries come in the order of the handler's parameters, and
//   inside a struct in the order of its field list. A value of the path has the name from its braces as its field.
//   A body that is no JSON, a body over a limit of the reader (JUMPER-JSON-0005 for its nesting, JUMPER-JSON-0007 for
//   the items of its lists), and a body whose outermost value is of the wrong kind give 400 too, and have no entry.
//   Nothing of the request is thrown as an exception.
//
// What a handler returns:
//   - Nothing: 204.
//   - A struct with a field list, or a `std::vector` of one: 200 with the JSON of `jumper::to_json`. Such a route
//     answers 406, before the handler runs, to a request whose `accept` header admits no JSON. It admits JSON when it
//     is absent, or when one entry is `application/json`, `application/*`, `*/*` or a type that ends in `+json`,
//     without `q=0` in any spelling, such as `q=0.0`.
//   - A `std::optional` of those: the same, or 404 when it is empty.
//   - `jumper::Response`: that answer, for another status, a header or another content type. Nothing asks about
//     `accept` then: a route that answers 201 with a body checks the header itself, or sends JSON to everybody.
//   - `jumper::Result<T, E>` of those, with an E that is an exception: the answer of the T, or what `throw` of the E
//     gives. `jumper::Result<void, E>` is 204, or that failure.
//   - `jumper::Task<T>` of those: an awaiting handler. It runs on an event loop, and it must not block. It takes
//     every value by value: the values of a request are gone when the task runs.
//   A plain handler runs on a thread of the plain pool, and it may block. When that pool is full, the answer is 503.
//   Nothing can interrupt plain code. In a long handler, call `jumper::Context::current().check()` now and then: it
//   throws jumper::Cancelled when the request was asked to end, which is at its time limit, near the end of a stop, and
//   when its client is gone. One time limit holds for every route: `server.request-timeout`, in <jumper/http/http.hpp>.
//   Handlers run for many requests at the same time, on several threads, and so does a middleware. One object serves
//   them all, so what it changes needs a guard, as in every component.
//
// What a failure gives. No answer of the library holds the text of an exception, a file path, a type name or a
// statement of a database:
//   - `jumper::Problem`, thrown by a handler or held by its Result: the problem as it was written.
//   - A jumper::Error with the code JUMPER-BASE-0004, which `jumper::DeadlineExceeded` carries: 504. A time limit of
//     the handler ended a call to something slower. The code decides, so an error that a Result held counts too.
//   - Every other exception: 500. The server logs the exception once, at the level error, under the context of the
//     request, when it leaves the handler or the middleware that threw it: before a middleware further out sees it.
//   - `jumper::Cancelled` is no failure: the client is gone, the limit of the request is over, or the application
//     stops. Let it pass.
//   - Every answer that the library makes itself with a status from 400 up is a problem, as RFC 9457 writes it: the
//     400, 404, 405, 406, 415, 500, 503 and 504 of this file, and every refusal of the server. It has `status` and
//     `title`, and `instance` unless the server refused the target itself or never read it whole. From 400 to 415 it
//     also has a `detail`: a fixed text for each cause, which may be the title again, and no part of the request.
//
// Which route answers:
//   - A route is a method and a path. A part of the path is text, or one parameter in braces. A request matches when
//     it has the same parts, letter for letter: `/Orders`, `/orders/` and `/orders//7` do not match `/orders/{id}`.
//     A parameter matches one part that is not empty. The server has decoded the path before (its rule S5).
//   - A path that no route of any method matches: 404. A path that has routes, but none for the method: 405, with
//     `allow`: the methods of those routes, joined with `,`. That holds for every other method too, also for one that
//     nobody knows. A GET route also answers HEAD, without the body. OPTIONS is answered with 200, no body, and
//     `allow`: the same methods, HEAD after GET, and OPTIONS.
//   - When several routes of the method match, the one with the fewest parameters wins, and then the one with the
//     longest path, where a parameter counts as one letter. Two routes of one method that can match one path and are
//     equal in both stop the start with JUMPER-WEB-0002, and so do two routes with one method and one path, with
//     JUMPER-WEB-0001. Both happen before the port opens.
//   - The checks of one request come in this order: 404, 405, 415, 406, and then the values, 400. Each 415 and 406
//     has the header `accept: application/json, application/*+json`.
//   - While a handler runs, `jumper::Context::current().name()` is its route, as written: `GET /orders/{id}`.
//     A HEAD request has the name of its GET route. The name is empty when no handler will run: for a 404, a 405
//     and an OPTIONS request. The trace is the one of the `traceparent` header, or a new one. With
//     `jumper.telemetry.follow-caller` as `false` it is always a new one. The identity is nobody until a middleware
//     gives one.
#pragma once

#include <jumper/async/async.hpp>
#include <jumper/base/context.hpp>
#include <jumper/base/error.hpp>
#include <jumper/container/container.hpp>
#include <jumper/http/http.hpp>
#include <jumper/json/json.hpp>
#include <jumper/web/detail/route.hpp>

#include <exception>
#include <memory>
#include <source_location>
#include <string>
#include <utility>
#include <vector>

// A name in this header may be the same as a global name in the user's file. That is no fault, so the compiler stays quiet about it here.
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(push)
#pragma warning(disable : 4456 4457 4458 4459)
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow"
#endif

namespace jumper {

/// An answer that says what is wrong, as `application/problem+json` (RFC 9457). Throw it from a handler, or return it
/// in a `jumper::Result<T, jumper::Problem>` where the caller is expected to send a wrong request.
///
///     if (order.closed) throw jumper::Problem{409, "the order is closed"};
///
/// The body has `status`, `title`, `detail` when there is one, and `instance`: the path of the request as it was sent,
/// with its escapes and without the query. It has `type` only when one was given, and `errors` only when there are
/// entries: a list of objects with `field` and `rule`. The server writes what is given here, so write nothing that the
/// client may not see. 0.1 has no member of your own: a body with one is a `jumper::Response` that you write yourself.
class [[nodiscard("jumper: a Problem does nothing by itself. Write throw before it, or return it")]] Problem : public std::exception {
public:
    /// One value that was refused: the field as JSON writes it, `lines[0].quantity`, and the rule that it broke,
    /// `at_least(1)`. Never the value.
    struct Invalid {
        std::string field;
        std::string rule;
    };

    /// `status` is from 400 to 599: anything else throws jumper::Error with JUMPER-HTTP-0004. The title is the
    /// standard phrase of the status, `Conflict`, until `with_title` gives another.
    [[nodiscard("jumper: a Problem does nothing by itself. Write throw before it, or return it")]] explicit Problem(int status, std::string detail = {});
    /// For a text that the handler read itself: each fault of `refused` that has the details `field` and `rule` becomes
    /// one entry of `errors`. Nothing else of the error is copied: no reason, no other detail. `detail()` is empty.
    /// A text that is no JSON has no such fault, so `errors()` is then empty, and the problem is still the refusal.
    ///
    ///     const auto order = jumper::from_json<shop::Order>(request.body());
    ///     if (!order) throw jumper::Problem{400, order.error()};
    [[nodiscard("jumper: a Problem does nothing by itself. Write throw before it, or return it")]] Problem(int status, const Error& refused);

    int status() const noexcept;
    const std::string& title() const noexcept;
    const std::string& detail() const noexcept;
    /// Empty: the body has no `type`, which a client reads as `about:blank`.
    const std::string& type() const noexcept;
    const std::vector<Invalid>& errors() const noexcept;

    /// Each gives a new problem, and leaves this one as it was.
    Problem with_title(std::string title) const;
    Problem with_type(std::string type) const;
    Problem with_error(std::string field, std::string rule) const;

    /// The answer that the server sends for this problem. So `co_return jumper::Problem{401};` works in a middleware,
    /// and `return jumper::Problem{409};` in a handler that returns a jumper::Response.
    /// The answer has this problem as its `failure()`, as if it had been thrown: a transaction around it rolls back.
    /// To answer 409 and keep the work, return `jumper::Response{409}`. The server adds `instance` when it sends the
    /// answer, unless `with_body` gave it another body.
    Response response() const;
    operator Response() const { return response(); }
    /// The title.
    const char* what() const noexcept override;

private:
    struct State;
    std::shared_ptr<const State> state_; // A copy never throws.
};

/// A handler parameter: the query of the request, read into a struct with a field list.
///
///     struct Search { std::optional<std::string> customer; int page_size = 20; };     // ?customer=ann&pageSize=50
///     std::vector<shop::Order> search(jumper::Query<Search> search) { return orders_.of(search->customer, search->page_size); }
///
/// A parameter has the name of its field as JSON writes it: `page_size` is `pageSize`. Its value is decoded as
/// `Request::query` decodes it, with `+` as a space, and then read as the text of a setting is: `50`, `true`, `30s`.
/// A comma never splits a value. A parameter that is absent keeps the default of the struct, and fails a field marked
/// `required`. A parameter that is there without a value, `?pageSize=` or `?flag`, is an empty text: that is a fault
/// for a number, a bool, a duration and a moment in time, also in a std::optional. A name that no field has is
/// ignored. When a name comes several times, a `std::vector` takes each value, and every other field reads the
/// values joined with `,`.
/// The rules of the list are checked for every field, also for one that kept its default. A field is a bool, a number,
/// a std::string, a duration or a moment in time, or a std::optional or std::vector of one: a struct inside and
/// bytes do not compile. A moment in time is sent with `Z`, `?since=2026-12-01T00:00:00Z`: the `+` of an offset
/// would arrive as a space, so a client writes it as `%2B`.
template <class T> struct Query {
    T value{};
    T* operator->() noexcept { return &value; }
    const T* operator->() const noexcept { return &value; }
    T& operator*() noexcept { return value; }
    const T& operator*() const noexcept { return value; }
};

/// What the function that you give to `jumper::routes` receives: the routes of the component C.
template <class C> class Routes {
public:
    /// Adds a route to a member function of the component. The route is a method, one space and a path, and the
    /// handler takes one value for each parameter in braces: see the top of this file. A handler that does not fit its
    /// route does not compile, and the sentence says what to write.
    ///
    ///     r.route<"GET /orders/{id}/lines/{line}">(&OrderApi::line);       // shop::Line line(long long id, int line)
    ///
    /// The route is written out in the brackets: a constant with the text does not work. A handler has a name of its
    /// own: the compiler cannot choose between two functions of one name, and says so in its own words.
    template <detail::route_text Line, class F>
    void route(F handler, typename detail::handler_marks<F>::list marks = detail::handler_marks<F>::all(), std::source_location at = std::source_location::current()) {
        detail::add_route<C, Line, F>(component_, routes_, handler, marks, at);
    }

    // The guesses without a route in the angle brackets, each with a sentence in place of the compiler's own.
    template <class... A> void route(A&&...) { detail::write_the_route_in_angle_brackets<A...>(); }
    template <class... A> void get(A&&...) { detail::write_the_route_in_angle_brackets<A...>(); }
    template <class... A> void post(A&&...) { detail::write_the_route_in_angle_brackets<A...>(); }
    template <class... A> void put(A&&...) { detail::write_the_route_in_angle_brackets<A...>(); }
    template <class... A> void patch(A&&...) { detail::write_the_route_in_angle_brackets<A...>(); }

    explicit Routes(C& component) noexcept : component_(&component) {}           // For the library.
    std::vector<detail::route> take() && noexcept { return std::move(routes_); } // For the library.
    Routes(const Routes&) = delete;
    Routes& operator=(const Routes&) = delete;

private:
    C* component_;
    std::vector<detail::route> routes_;
};

/// Lists the routes of one component. The function is a lambda that captures nothing, and it takes the routes of the
/// component by its type. The component itself is added as every other one, and a domain class needs no change.
///
///     jumper::routes(app, [](jumper::Routes<shop::Orders>& r) { r.route<"GET /orders/{id}">(&shop::Orders::find); });
///
///   - The list needs `jumper::starters::web` in the list of the application. Without it, the start and
///     `--jumper-check` report JUMPER-CTR-0001: a missing component, wanted at the line of this call.
///   - The function runs while the application starts, when the component has been built. So `Application::check()`
///     and `--jumper-check` see that the component and the starter are there, and they do not see two routes with one
///     path: the start reports those.
///   - A component may have several lists. When a test replaces the component, the routes call the object that the
///     test gave, as a C: a handler that is not virtual runs the code of C on that object.
template <class F> void routes(Registry& app, F, std::source_location at = std::source_location::current()) { detail::add_routes<Registry, F>(app, at); }
/// The same for a starter.
template <class F> void routes(StarterRegistry& starter, F, std::source_location at = std::source_location::current()) {
    detail::add_routes<StarterRegistry, F>(starter, at);
}

/// The rest of the way of one request: the middleware that comes later, and then the handler.
class Next {
public:
    /// Sends the request on. Awaiting the task gives the answer that the server would send. It gives an answer for a
    /// failure too: when the handler threw, the answer is the one from the top of this file, and
    /// `Response::failure()` holds the exception.
    /// When the request was asked to end, the wait ends with jumper::Cancelled, and the lines after it do not run.
    /// There is one exception, as in every wait for code that nothing can interrupt: when the rest still gave its
    /// answer, the wait gives that answer, and the next wait of the request throws jumper::Cancelled.
    /// Call it once, or not at all. A second call throws jumper::Error with JUMPER-WEB-0004 at once, and no handler
    /// runs twice. The route stays the one that was chosen: its handler reads the path values of the request that
    /// arrived, and the query, the headers and the body of the request that is given here.
    Task<Response> operator()(Request request);

    explicit Next(std::shared_ptr<detail::chain> rest) noexcept : rest_(std::move(rest)) {} // For the library.

private:
    std::shared_ptr<detail::chain> rest_;
};

/// Code around every request: a header on every answer, a login, a transaction. Derive from it and add the class as a
/// component, given as a middleware: `app.add<Login>(jumper::deps<Keys>{}).as<jumper::Middleware>();`
///
///     class RequestId final : public jumper::Middleware {
///     public:
///         jumper::Task<jumper::Response> handle(jumper::Request request, jumper::Next next) override {
///             const std::string id = request.header("x-request-id").value_or(new_id());
///             const jumper::Response answer = co_await next(std::move(request));
///             co_return answer.with_header("x-request-id", id);
///         }
///     };
///
///   - Without `.as<jumper::Middleware>()` the class would be built and never called, and every route would be open.
///     So the start fails then, with JUMPER-WEB-0003, which names the class. See that code for what the start checks.
///   - `handle` is an awaiting function on the event loop of the request. It must not block: wrap a call that blocks in
///     `jumper::blocking`. Write `co_return co_await next(...)`: without `co_await` the task is no answer.
///   - It runs for every request that the server did not refuse itself, and also for a request that no route matches.
///     The route is chosen before: `jumper::Context::current().name()` says which, and it is empty when there is none.
///     The answers that the server makes itself, for its rules S and L, pass no middleware.
///   - To leave one route open, compare the whole name, with its method: `if (jumper::Context::current().name() ==
///     "GET /health") co_return co_await next(std::move(request));`. The name is never the path alone. A HEAD request
///     has the name of its GET route, so it passes too.
///   - The middleware with the lowest `order()` runs first on the way in, and last on the way out. Two with one number
///     run in an order that is the same in every run, and that carries no meaning: when the order of two matters, give
///     them two numbers.
///   - To refuse, return an answer and do not call `next`: `co_return jumper::Problem{401};`. It runs for OPTIONS
///     too, so a login lets a request pass that carries nothing to protect, such as the preflight of a browser.
///   - To give the request an identity, run the rest under a context: `co_return co_await jumper::with(
///     jumper::Context::current().with_identity(jumper::Identity{subject}), next(std::move(request)));`
///     The subject names who acts, and it is logged: it is never the key or the token itself.
///   - A `handle` that throws is a failure as a handler's is: the middleware before it gets the answer for it.
///   - To commit or roll back, read `answer.failure()`: it is set when the handler threw, when its Result held an
///     error, and when it returned a `jumper::Problem`. It is null for a `jumper::Response` that the handler made
///     itself, also for `jumper::Response{409}`. An answer keeps its failure through `with_header` and `with_body`.
///     An answer that a middleware makes anew has none, so change the answer of `next`, and do not copy it by hand.
///   - After a cancellation nothing may wait. What must be undone then is undone by a destructor that does not wait:
///     hold a transaction in an object that rolls back when it is destroyed, and await only the commit.
class Middleware : public detail::jumper_collected {
public:
    ~Middleware() override;
    /// Lower runs first on the way in. Negative numbers are for what must see every request, such as a request id.
    virtual int order() const noexcept { return 0; }
    virtual Task<Response> handle(Request request, Next next) = 0;
    Middleware(const Middleware&) = delete;
    Middleware& operator=(const Middleware&) = delete;

protected:
    Middleware() = default;
};

namespace starters {
/// The web starter: the server (`jumper::HttpServer`, with its settings in <jumper/http/http.hpp>), and the router, which
/// takes every list of routes and every `jumper::Middleware`. It needs `jumper::starters::async`.
inline constexpr Starter web{"web", detail::web_parts};
} // namespace starters

namespace codes {
/// Two routes have one method and one path. Parameters in braces are equal whatever their names.
/// Details: `route`, and one `seen_at` with its line for each.
inline constexpr Code same_route{"JUMPER-WEB-0001"};
/// Two routes of one method can match one path, and neither is more specific. Details: one `route` with its line for
/// each. Give one of them a text where the other has a parameter.
inline constexpr Code rival_routes{"JUMPER-WEB-0002"};
/// A middleware is in no chain: it was added without `.as<jumper::Middleware>()`, or a test replaced it by its class
/// and did not give its object as a middleware too. Write `app.add<Login>(...).as<jumper::Middleware>()`, and in the
/// test `app.provide<jumper::Middleware>(fake)` beside the `replace`. Details: one `middleware` for each, with the class
/// that stands in `add<...>`, `provide<...>` or `replace<...>`.
/// The start checks this before the port opens: every component of this application whose class derives from
/// `jumper::Middleware`, built by it or given with `provide` or `replace`, must be in the chain. A middleware that
/// another one holds as a member is no component, and neither is an object that a test built and gave to nobody.
/// `Application::check()` builds nothing, and does not see it. The start reads no object of another application.
/// It asks each object for its class. So it does not matter which base class comes first, which thread built the object,
/// or that a making function built a class derived from the one in `add<...>`.
/// Four kinds of object are not found, all given or made as a class that is itself no middleware: that class has no
/// virtual function, or the class of the object was built without run-time type information, has `jumper::Middleware`
/// as a base class twice, or has it or the class in the brackets as a base class that is not public. When the class in
/// the brackets is a middleware, the start sees that one, and not a second one in the same object.
/// A middleware that another one takes in its constructor is a component, and is refused too: hold it as a member.
inline constexpr Code middleware_not_listed{"JUMPER-WEB-0003"};
/// A middleware called `next` twice for one request. Details: `route`.
inline constexpr Code next_called_twice{"JUMPER-WEB-0004"};
} // namespace codes

} // namespace jumper

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
