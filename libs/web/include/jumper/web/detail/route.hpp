// The inside of <jumper/web/web.hpp>: how a route is read while the file compiles, how the values of a handler are
// taken, and what the router keeps. Include <jumper/web/web.hpp>, and read that file: nothing here is a public name.
#pragma once

#include <jumper/async/async.hpp>
#include <jumper/base/describe.hpp>
#include <jumper/base/result.hpp>
#include <jumper/container/container.hpp>
#include <jumper/http/http.hpp>
#include <jumper/json/json.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <limits>
#include <optional>
#include <source_location>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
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

template <class T> struct Query;
template <class C> class Routes;

namespace detail {

struct taking; // One request on its way into a handler: its values, and every fault found in them. Only the library sees inside.
struct chain;  // What is left of the middleware of one request.
void web_parts(StarterRegistry& starter);
// A component of the web starter that needs nothing. Each list of routes needs it, so routes without the starter in
// the list are a missing component, which the start and the check report with the line of `jumper::routes`.
class web_starter {};

// ---- The route, read while the file compiles.

template <std::size_t N> struct route_text {
    char letters[N]{};
    consteval route_text(const char (&from)[N]) noexcept {
        for (std::size_t at = 0; at < N; ++at) letters[at] = from[at];
    }
    constexpr std::string_view view() const noexcept { return {letters, N - 1}; }
};
struct route_facts {
    bool has_method = false;   // GET, POST, PUT, PATCH or DELETE, and then one space.
    bool has_path = false;     // Begins with /, no / at the end, no empty part, and only letters that need no escape.
    bool braces_fit = false;   // Each parameter in braces is one whole part, with a name.
    bool names_differ = false; // No two parameters in braces have one name.
    bool is_get = false;
    std::size_t braces = 0;
};
// The part of the path that begins after the / at `from`. Afterwards `from` is the place of the next /.
constexpr std::string_view part_after(std::string_view path, std::size_t& from) noexcept {
    const std::size_t end = path.find('/', from + 1);
    const std::string_view part = path.substr(from + 1, end == std::string_view::npos ? end : end - from - 1);
    from = end;
    return part;
}
// It takes a copy: with -fsanitize=undefined, GCC finds no constant in a search that runs inside a template argument.
template <std::size_t N> constexpr route_facts read_route(const route_text<N> text) noexcept {
    const std::string_view line = text.view();
    route_facts facts;
    const std::size_t space = line.find(' ');
    const std::string_view method = line.substr(0, space);
    facts.has_method = space != std::string_view::npos && (method == "GET" || method == "POST" || method == "PUT" || method == "PATCH" || method == "DELETE");
    if (!facts.has_method) return facts;
    facts.is_get = method == "GET";
    const std::string_view path = line.substr(space + 1);
    facts.has_path = !path.empty() && path.front() == '/' && (path.size() == 1 || path.back() != '/');
    facts.braces_fit = facts.names_differ = true;
    for (std::size_t next = 0; facts.has_path && path.size() > 1 && next != std::string_view::npos;) {
        const std::string_view part = part_after(path, next);
        const bool in_braces = part.find_first_of("{}") != std::string_view::npos;
        if (part.empty() || part == "." || part == "..") facts.has_path = false;
        if (in_braces && (part.size() < 3 || part.front() != '{' || part.back() != '}')) facts.braces_fit = false;
        for (std::size_t at = 0; at < part.size(); ++at) {
            const char letter = part[at];
            const bool is_word = (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z') || (letter >= '0' && letter <= '9') || letter == '_';
            const bool is_brace = letter == '{' || letter == '}';
            if (!is_word && !is_brace && letter != '-' && letter != '.' && letter != '~') facts.has_path = false;
            if (in_braces && !is_word && at != 0 && at + 1 != part.size()) facts.braces_fit = false;
        }
        for (std::size_t later = next; in_braces && later != std::string_view::npos;)
            if (part_after(path, later) == part) facts.names_differ = false;
        facts.braces += in_braces;
    }
    return facts;
}

// ---- What a handler takes and returns.

enum class taken_as : unsigned char { nothing, path, body, query, request, json };
// short, int, long, long long, and their unsigned forms. A bool and the character types are no numbers of a path.
template <class A>
inline constexpr bool is_whole_number = std::is_integral_v<A> && sizeof(A) > 1 && !std::is_same_v<A, bool> && !std::is_same_v<A, wchar_t> &&
                                        !std::is_same_v<A, char8_t> && !std::is_same_v<A, char16_t> && !std::is_same_v<A, char32_t>;
template <class A> inline constexpr bool is_query = false;
template <class T> inline constexpr bool is_query<Query<T>> = true;
template <class A> inline constexpr bool is_body = described<A>;
template <class T> inline constexpr bool is_body<std::vector<T>> = described<T>;
template <class A>
inline constexpr taken_as taken = std::is_same_v<A, std::string> || is_whole_number<A> ? taken_as::path
                                  : std::is_same_v<A, Request>                                                                         ? taken_as::request
                                  : std::is_same_v<A, Json>                                                                            ? taken_as::json
                                  : is_body<A>                                                                                         ? taken_as::body
                                                                                                                                       : taken_as::nothing;
template <class T> inline constexpr taken_as taken<Query<T>> = described<T> ? taken_as::query : taken_as::nothing;

template <class R> inline constexpr bool is_answer = std::is_void_v<R> || std::is_same_v<R, Response> || is_body<R>;
template <class T> inline constexpr bool is_answer<std::optional<T>> = is_body<T>;
template <class T, class E> inline constexpr bool is_answer<Result<T, E>> = is_answer<T> && std::is_base_of_v<std::exception, E>;
template <class R> inline constexpr bool is_task = false;
template <class T> inline constexpr bool is_task<Task<T>> = true;
template <class R> inline constexpr bool is_handler_answer = is_answer<R>;
template <class T> inline constexpr bool is_handler_answer<Task<T>> = is_answer<T>;

// The parts of a member function: its class, what it returns, and what it takes.
template <class... A> struct taken_list {};
template <class F> struct handler_parts {
    using owner = void;
    using answer = void;
    using takes = taken_list<>;
};
template <class C, class R, class... A> struct handler_parts<R (C::*)(A...)> {
    using owner = C;
    using answer = R;
    using takes = taken_list<A...>;
};
template <class C, class R, class... A> struct handler_parts<R (C::*)(A...) const> : handler_parts<R (C::*)(A...)> {};
template <class C, class R, class... A> struct handler_parts<R (C::*)(A...) noexcept> : handler_parts<R (C::*)(A...)> {};
template <class C, class R, class... A> struct handler_parts<R (C::*)(A...) const noexcept> : handler_parts<R (C::*)(A...)> {};
template <class C, class R, class... A> struct handler_parts<R (C::*)(A...) &> : handler_parts<R (C::*)(A...)> {};
template <class C, class R, class... A> struct handler_parts<R (C::*)(A...) const&> : handler_parts<R (C::*)(A...)> {};
template <class C, class R, class... A> struct handler_parts<R (C::*)(A...) & noexcept> : handler_parts<R (C::*)(A...)> {};
template <class C, class R, class... A> struct handler_parts<R (C::*)(A...) const& noexcept> : handler_parts<R (C::*)(A...)> {};

// A query is a list of texts, so a struct in jumper::Query has only fields that one text can fill.
template <class V> inline constexpr bool is_one_text = std::is_arithmetic_v<V> || std::is_same_v<V, std::string> || is_duration<V>::value || is_moment<V>::value;
template <class L> inline constexpr bool reads_a_query = false;
template <class S, class... E>
inline constexpr bool reads_a_query<list_of<S, E...>> = ((E::skipped || is_one_text<typename inside<typename E::value>::type>) && ...);
template <class A> inline constexpr bool is_flat_query = true;
template <class T>
    requires described<T>
inline constexpr bool is_flat_query<Query<T>> = reads_a_query<std::remove_cvref_t<decltype(describe(type<T>{}))>>;
template <class A> consteval bool takes_an_enum() {
    if constexpr (is_query<A>) return has_enum_field<decltype(A::value)>();
    else return has_enum_field<A>();
}

// Two fields with one name in JSON, in what a handler takes or returns. The sentence is in <jumper/json/json.hpp>.
template <class A> inline constexpr bool named_once = json_names_checked<A>::differ;
template <class T> inline constexpr bool named_once<Query<T>> = json_names_checked<T>::differ;
template <class T> inline constexpr bool named_once<Task<T>> = named_once<T>;
template <class T, class E> inline constexpr bool named_once<Result<T, E>> = named_once<T>;

// The checks stand in a struct for each parameter, so that the compiler's message names the type that it refuses.
template <class A> inline constexpr bool can_be_taken = taken<std::remove_cvref_t<A>> != taken_as::nothing;
template <class A>
inline constexpr bool fits_a_handler = can_be_taken<A> && is_flat_query<std::remove_cvref_t<A>> && !takes_an_enum<std::remove_cvref_t<A>>() && named_once<std::remove_cvref_t<A>>;
template <class A> struct checked_parameter {
    static_assert(can_be_taken<A>, "jumper: a handler cannot take this parameter. It takes a std::string or a whole number for each parameter in braces, one struct "
                                   "with a field list (or a std::vector of one) for the JSON body, jumper::Query<T> for the query, jumper::Request and jumper::Json. "
                                   "A struct needs constexpr auto describe(jumper::type<T>) in its own namespace, in a header that this file includes");
    static_assert(!can_be_taken<A> || is_flat_query<std::remove_cvref_t<A>>,
                  "jumper: a struct in jumper::Query has only fields that one text can fill: a bool, a number, a std::string, a duration or a "
                  "std::chrono::system_clock::time_point, or a std::optional or std::vector of one. A struct inside a struct, and bytes, "
                  "come with the JSON body");
    static_assert(!can_be_taken<A> || !takes_an_enum<std::remove_cvref_t<A>>(),
                  "jumper: a field of this struct is an enum, and a field list has no enum in 0.1. Make the field a std::string, and check its words in the handler");
};
template <class R> inline constexpr bool gives_no_enum = !has_enum_field<R>();
template <class T> inline constexpr bool gives_no_enum<Task<T>> = gives_no_enum<T>;
template <class T, class E> inline constexpr bool gives_no_enum<Result<T, E>> = gives_no_enum<T>;
template <class R> struct checked_answer {
    static_assert(is_handler_answer<R>, "jumper: a handler cannot return this type. It returns nothing, a struct with a field list (or a std::vector or std::optional of "
                                        "one), a jumper::Response, a jumper::Result of those with an exception as its error, or a jumper::Task of those. "
                                        "For a text or another format, return jumper::Response{200}.with_body(text, \"text/plain\"). "
                                        "A struct needs constexpr auto describe(jumper::type<T>) in its own namespace, in a header that this file includes");
    static_assert(!is_handler_answer<R> || gives_no_enum<R>,
                  "jumper: a field of this struct is an enum, and a field list has no enum in 0.1. Make the field a std::string, and write its word in the handler");
};
template <taken_as Kind, class... A> inline constexpr std::size_t count_taken = (std::size_t{taken<std::remove_cvref_t<A>> == Kind} + ... + 0);
// How many values of the path stand before the parameter with this index.
template <class... A> constexpr std::size_t path_values_before(std::size_t index) noexcept {
    const bool from_path[] = {taken<std::remove_cvref_t<A>> == taken_as::path..., false};
    std::size_t before = 0;
    for (std::size_t at = 0; at < index; ++at) before += from_path[at];
    return before;
}

// The values of a handler must match the parameters in braces of its route. C++20 cannot put the name of a parameter
// into a message, so a sentence names the parameter by its place.
template <std::size_t Braces, std::size_t Values> constexpr bool values_match_braces() noexcept {
    static_assert(!(Braces > Values && Values == 0), "jumper: the handler takes no value for the 1st parameter in braces of its route. A handler takes one "
                                                    "std::string or one whole number for each parameter in braces, in the order of the route");
    static_assert(!(Braces > Values && Values == 1), "jumper: the handler takes no value for the 2nd parameter in braces of its route. A handler takes one "
                                                    "std::string or one whole number for each parameter in braces, in the order of the route");
    static_assert(!(Braces > Values && Values == 2), "jumper: the handler takes no value for the 3rd parameter in braces of its route. A handler takes one "
                                                    "std::string or one whole number for each parameter in braces, in the order of the route");
    static_assert(!(Braces > Values && Values > 2), "jumper: the handler takes no value for the last parameter in braces of its route. A handler takes one "
                                                   "std::string or one whole number for each parameter in braces, in the order of the route");
    static_assert(!(Values > Braces), "jumper: the handler takes more std::string and whole-number values than its route has parameters in braces. Each of them is "
                                      "filled from one parameter in braces: \"GET /orders/{id}\". For a value of the query, take a jumper::Query<T>. For the "
                                      "body as text, take a jumper::Request and read request.body()");
    return Braces == Values;
}

// The marks of the field lists that a handler uses, worked out in the file of the route: see `mark_of` in
// <jumper/base/describe.hpp>. One for each parameter, and the last one for the answer.
template <class R> consteval list_mark answer_mark() {
    if constexpr (is_task<R>) return answer_mark<typename R::value_type>();
    else if constexpr (is_optional<R>::value || is_list<R>::value) return answer_mark<typename R::value_type>();
    else if constexpr (described<R>) return mark_of<R>();
    else return {0};
}
template <class T, class E> consteval list_mark result_mark(type<Result<T, E>>) { return answer_mark<T>(); }
template <class R> consteval list_mark result_mark(type<R>) { return answer_mark<R>(); }
template <class T> consteval list_mark result_mark(type<Task<T>>) { return result_mark(type<T>{}); }
template <class A> consteval list_mark taken_mark() {
    if constexpr (is_query<A>) return mark_of<decltype(A::value)>();
    else return answer_mark<A>();
}
template <class R, class Takes> struct signature_marks;
template <class R, class... A> struct signature_marks<R, taken_list<A...>> {
    using list = std::array<list_mark, sizeof...(A) + 1>;
    static consteval list all() { return {taken_mark<std::remove_cvref_t<A>>()..., result_mark(type<R>{})}; }
};
template <class F> using handler_marks = signature_marks<typename handler_parts<F>::answer, typename handler_parts<F>::takes>;

// ---- The values, read by the library. None of these throws for what a client sent: a fault is kept in `in`.

std::string take_text(taking& in, std::size_t place);
std::intmax_t take_number(taking& in, std::size_t place, std::intmax_t least, std::intmax_t most);
std::uintmax_t take_number(taking& in, std::size_t place, std::uintmax_t most);
void take_body(taking& in, const shape& fields, list_mark mark, void* object);
void take_query(taking& in, const shape& fields, list_mark mark, void* object);
Json take_json(taking& in);
Request request_of(const taking& in);
bool refused(const taking& in) noexcept;
Response refusal(const taking& in);                                            // 400, with every fault.
Response answer_json(const shape& fields, list_mark mark, const void* object); // 200
Response answer_missing();                                                     // 404
Response answer_failure(std::exception_ptr failure);                           // What `throw` of it gives.

// `place` counts the values of the path that stand before this one.
template <class A> A take(taking& in, std::size_t place, list_mark mark) {
    if constexpr (std::is_same_v<A, std::string>) {
        return take_text(in, place);
    } else if constexpr (std::is_signed_v<A>) {
        return static_cast<A>(take_number(in, place, std::intmax_t{(std::numeric_limits<A>::min)()}, std::intmax_t{(std::numeric_limits<A>::max)()}));
    } else if constexpr (std::is_integral_v<A>) {
        return static_cast<A>(take_number(in, place, std::uintmax_t{(std::numeric_limits<A>::max)()}));
    } else if constexpr (std::is_same_v<A, Request>) {
        return request_of(in);
    } else if constexpr (std::is_same_v<A, Json>) {
        return take_json(in);
    } else if constexpr (is_query<A>) {
        A query{};
        take_query(in, shape_of<decltype(A::value)>(), mark, &query.value);
        return query;
    } else {
        A body{};
        take_body(in, shape_of<A>(), mark, &body);
        return body;
    }
}

template <class R> Response answer_of(R&& result, list_mark mark);
template <class E> Response answer_of_result(const Result<void, E>& result, list_mark) {
    return result ? Response{204} : answer_failure(std::make_exception_ptr(result.error()));
}
template <class T, class E> Response answer_of_result(const Result<T, E>& result, list_mark mark) {
    return result ? answer_of(*result, mark) : answer_failure(std::make_exception_ptr(result.error()));
}
template <class R> Response answer_of(R&& result, list_mark mark) {
    using bare = std::remove_cvref_t<R>;
    if constexpr (std::is_same_v<bare, Response>) {
        return std::forward<R>(result);
    } else if constexpr (is_optional<bare>::value) {
        return result ? answer_json(shape_of<typename bare::value_type>(), mark, &*result) : answer_missing();
    } else if constexpr (is_body<bare>) {
        return answer_json(shape_of<bare>(), mark, &result);
    } else {
        return answer_of_result(result, mark);
    }
}
inline Task<Response> answer_now(Response answer) { co_return answer; }
template <class T> Task<Response> answer_later(Task<T> task, list_mark mark) {
    if constexpr (std::is_void_v<T>) {
        co_await std::move(task);
        co_return Response{204};
    } else {
        co_return answer_of(co_await std::move(task), mark);
    }
}

// One call of a handler: read every value, refuse when one failed, call, and turn the result into an answer.
template <bool Awaits, class C, class F, class R, class... A, std::size_t... I>
std::conditional_t<Awaits, Task<Response>, Response> call_handler(C& component, F handler, taking& in, const std::array<list_mark, sizeof...(A) + 1>& marks,
                                                                   taken_list<A...>, type<R>, std::index_sequence<I...>) {
    // The values are read from left to right: a list in braces keeps its order.
    std::tuple<std::remove_cvref_t<A>...> values{take<std::remove_cvref_t<A>>(in, path_values_before<A...>(I), marks[I])...};
    constexpr std::size_t last = sizeof...(A);
    if constexpr (Awaits) {
        if (refused(in)) return answer_now(refusal(in));
        return answer_later((component.*handler)(std::forward<A>(std::get<I>(values))...), marks[last]);
    } else if constexpr (std::is_void_v<R>) {
        if (refused(in)) return refusal(in);
        (component.*handler)(std::forward<A>(std::get<I>(values))...);
        return Response{204};
    } else {
        if (refused(in)) return refusal(in);
        return answer_of((component.*handler)(std::forward<A>(std::get<I>(values))...), marks[last]);
    }
}

// One route of a component, as the router keeps it.
struct route {
    std::string_view line;                         // `GET /orders/{id}`
    std::source_location at;                       // Where it was written, for the faults of the start.
    bool takes_json = false;                       // 415 without a JSON content type.
    bool gives_json = false;                       // 406 when the client admits no JSON.
    std::function<Response(taking&)> plain;        // Runs on the plain pool.
    std::function<Task<Response>(taking&)> awaits; // Runs on the event loop of its request.
};
template <class R> inline constexpr bool gives_json = is_body<R>;
template <class T> inline constexpr bool gives_json<std::optional<T>> = true;
template <class T, class E> inline constexpr bool gives_json<Result<T, E>> = gives_json<T>;
template <class T> inline constexpr bool gives_json<Task<T>> = gives_json<T>;

// The routes that one call of `jumper::routes` listed. It is a component, so that the router finds every one with
// `jumper::All`, and so that `--jumper-explain` shows it with the line of that call.
class route_set final {
public:
    explicit route_set(std::vector<route> routes) noexcept : routes_(std::move(routes)) {}
    const std::vector<route>& routes() const noexcept { return routes_; }

private:
    std::vector<route> routes_;
};

// The checks of a handler against its route, and then the route itself.
template <class C, std::size_t Braces, bool IsGet, class F, class... A>
void add_checked(C* component, std::vector<route>& to, std::string_view line, F handler, const typename handler_marks<F>::list& marks, std::source_location at,
                 taken_list<A...>) {
    using answer = typename handler_parts<F>::answer;
    constexpr bool can_be_taken = (fits_a_handler<A> && ...);
    constexpr bool can_be_returned = is_handler_answer<answer> && gives_no_enum<answer> && named_once<answer>;
    static_cast<void>((sizeof(checked_parameter<A>) + ... + sizeof(checked_answer<answer>))); // The sentences for the two lines above.
    constexpr std::size_t bodies = count_taken<taken_as::body, A...> + count_taken<taken_as::json, A...>;
    constexpr std::size_t queries = count_taken<taken_as::query, A...>;
    static_assert(!can_be_taken || bodies <= 1, "jumper: a request has one body, and this handler takes two. Put both into one struct with a field list");
    static_assert(!can_be_taken || queries <= 1, "jumper: a request has one query, and this handler takes two jumper::Query<T>. Put the fields into one struct");
    static_assert(!can_be_taken || bodies != 1 || !IsGet, "jumper: a GET request has no body, and this handler takes one. Take the values from the query with "
                                                          "jumper::Query<T>: std::vector<Order> search(jumper::Query<Filter> filter)");
    if constexpr (can_be_taken && can_be_returned && bodies <= 1 && queries <= 1 && !(bodies == 1 && IsGet)) {
        constexpr bool awaits = is_task<answer>;
        constexpr bool by_value = !awaits || !(std::is_reference_v<A> || ...);
        static_assert(by_value, "jumper: an awaiting handler takes every value by value: Order order, not Order& order. The values of a request are "
                                "gone when the task runs");
        if constexpr (by_value && values_match_braces<Braces, count_taken<taken_as::path, A...>>()) {
            route added;
            added.line = line;
            added.at = at;
            added.takes_json = bodies == 1;
            added.gives_json = gives_json<answer>;
            auto call = [component, handler, marks](taking& in) {
                return call_handler<awaits>(*component, handler, in, marks, taken_list<A...>{}, type<answer>{}, std::index_sequence_for<A...>{});
            };
            if constexpr (awaits) added.awaits = std::move(call);
            else added.plain = std::move(call);
            to.push_back(std::move(added));
        }
    }
}
template <class C, route_text Line, class F>
void add_route(C* component, std::vector<route>& to, F handler, const typename handler_marks<F>::list& marks, std::source_location at) {
    using parts = handler_parts<F>;
    constexpr route_facts facts = read_route(Line);
    constexpr bool is_ours = !std::is_void_v<typename parts::owner> && std::is_base_of_v<typename parts::owner, C>;
    static_assert(facts.has_method, "jumper: a route is a method in capitals, one space and a path: r.route<\"GET /orders/{id}\">(&OrderApi::find). The methods "
                                    "are GET, POST, PUT, PATCH and DELETE. HEAD and OPTIONS are answered for you");
    static_assert(!facts.has_method || facts.has_path, "jumper: the path of a route begins with /, has no / at its end and no empty part, and is written with letters, "
                                                       "digits and - . _ ~ only. The query is no part of a route: the handler takes a jumper::Query<T>");
    static_assert(!facts.has_path || facts.braces_fit, "jumper: a parameter in braces is one whole part of the path, and its name is letters, digits and _: "
                                                       "\"GET /orders/{id}/lines/{line}\"");
    static_assert(!facts.braces_fit || facts.names_differ, "jumper: two parameters in braces of this route have one name. Give each a name of its own: "
                                                           "\"GET /orders/{order}/lines/{line}\"");
    static_assert(is_ours, "jumper: a handler is a member function of the component of these routes, and no lambda or free function: "
                           "r.route<\"GET /orders/{id}\">(&OrderApi::find), in a function that takes jumper::Routes<OrderApi>&");
    if constexpr (facts.has_method && facts.has_path && facts.braces_fit && facts.names_differ && is_ours) {
        static constexpr auto line = Line; // The text of the route lives as long as the program.
        add_checked<C, facts.braces, facts.is_get>(component, to, line.view(), handler, marks, at, typename parts::takes{});
    }
}
template <class... A> void write_the_route_in_angle_brackets() {
    static_assert(never<A...>, "jumper: a route is written in the angle brackets, with its method, so that the compiler can check the handler against it: "
                               "r.route<\"GET /orders/{id}\">(&OrderApi::find)");
}

// The component whose routes a function lists: the C of its parameter jumper::Routes<C>&.
template <class F> struct routed {
    using owner = void;
};
template <class F, class C> struct routed<void (F::*)(Routes<C>&) const> {
    using owner = C;
};
template <class F> struct routed_by : routed<void> {};
template <class F>
    requires requires { &F::operator(); }
struct routed_by<F> : routed<decltype(&F::operator())> {};

template <class Registry, class F> void add_routes(Registry& to, std::source_location at) {
    using C = typename routed_by<F>::owner;
    constexpr bool is_free = std::is_empty_v<F> && std::is_default_constructible_v<F>;
    static_assert(is_free, "jumper: the function that lists routes is a lambda that captures nothing: jumper::routes(app, [](jumper::Routes<OrderApi>& r) { ... }). "
                           "What a handler needs is a member of its component");
    static_assert(!is_free || !std::is_void_v<C>, "jumper: the function that lists routes takes the routes of one component, with the type written out: "
                                                  "[](jumper::Routes<OrderApi>& r) { r.route<\"GET /orders/{id}\">(&OrderApi::find); }");
    if constexpr (is_free && !std::is_void_v<C>) {
        to.template add<route_set>(
            deps<C, web_starter>{},
            [](C& component, web_starter&) {
                Routes<C> listed{component};
                F{}(listed);
                return route_set{std::move(listed).take()};
            },
            at);
    }
}

} // namespace detail
} // namespace jumper

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
