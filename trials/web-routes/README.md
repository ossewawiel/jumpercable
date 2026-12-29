# Trial 7: how a route is written, what a wrong one says, and what a route costs to compile

Issue #14, stage 2. It settles three points of D-58 by trying. This is throwaway code. Nothing may build on it.

## 1. The message for a handler that does not fit its route (WEB-01)

`message/` holds three forms of one mistake: the route has two parameters in braces, and the handler takes one value.

| Form | The user writes | Where the check runs |
|---|---|---|
| A | `r.get("/orders/{id}/lines/{line}", &Api::find)` | In the constructor of the pattern, which is `consteval`. The message is the name of a function that is never defined, as `jumper::Logger` does it |
| B | `r.route<"GET /orders/{id}/lines/{line}">(&Api::find)` | In a `static_assert`, because the route is a template argument |
| C | As B | As B, and the name of the parameter is cut out of the route and put into a template argument, so that the compiler prints it |

The first error line of each compiler, with the path cut off:

| Compiler | Form A | Form B | Form C |
|---|---|---|---|
| Clang 21.1.8 (Windows, and the lane) | `call to consteval function 'trial::pattern_for<...>::pattern_for<26ULL>' is not a constant expression`. Our words follow in a note | `static assertion failed due to requirement '...': jumper: the handler takes no value for the 2nd parameter in braces ...` | `implicit instantiation of undefined template 'trial::the_handler_takes_no_value_for_the_parameter_in_braces<text<5>{"line"}>'` |
| GCC 14.4 and GCC 15.3 (the lanes) | `call to consteval function 'trial::pattern_for<...>("/orders/{id}/lines/{line}")' is not a constant expression`. Our words are the second error | `static assertion failed: jumper: the handler takes no value for the 2nd parameter in braces ...` | `invalid application of 'sizeof' to incomplete type '...<trial::text<5>{"line"}>'` |
| MSVC 19.52 (Visual Studio 2026) | `C7595: ... call to immediate function is not a constant expression`. Our words follow in the third note | `C2338: static assertion failed: 'jumper: the handler takes no value for the 2nd parameter in braces ...'` | It does not build the name: `C7595` in `name_of`. Where it prints a text of a template argument, it prints numbers: `text<30>{char71,69,84,...}` |

**Result.** Form B is the only one whose first error is our sentence on all four compilers. Form C names the parameter by its name on GCC and
Clang, and it cannot on MSVC, which prints the letters of a template argument as numbers. So the sentence names the parameter by its place:
"the 2nd parameter in braces". C++20 has no way to put a computed text into a `static_assert`. C++26 has one (P2741), and the library's own
sources are C++23, so the name itself must wait.

Every compiler also prints the route in the note that follows, and the line of the user. Clang and GCC print it as text. MSVC prints it as numbers.

`first_lines.sh` prints the lines above for the compiler of a lane.

## 2. What a route costs to compile

`cost/make.py` writes a file with N routes of five kinds: a value from the path with an optional answer, a body, a query, two values from the
path with no answer, and an awaiting handler. Every fifth route has two structs of its own with a field list. With `shared`, all routes use the
same two structs. Each number is the time of one compiler run that writes an object file without optimisation, on the owner's PC.

| File | Clang 21.1.8, `-c -O0` | MSVC 19.52, `/c /Od` |
|---|---|---|
| Only `<jumper/async/async.hpp>` | 2.0 s | 2.6 s |
| Only `<jumper/web/web.hpp>` | 2.2 s | 2.6 s |
| 50 routes, 20 structs | 3.9 s | 5.3 s |
| 200 routes, 80 structs | 7.9 to 9.2 s | 11.1 s |
| 200 routes, 2 structs | 3.0 to 3.4 s | 4.6 s |

Clang ran each file three times, and the table gives the range where the runs differ by more than 0.1 s. MSVC ran each file once.

**Result.**
- The include costs 0.2 s more than `<jumper/async/async.hpp>` alone on Clang, and nothing that this measurement can show on MSVC.
- A route whose handler has a form that the file has seen before costs about 5 ms on Clang and 10 ms on MSVC.
- A route with a new form and new structs costs about 33 ms on Clang and 43 to 55 ms on MSVC. Trial 1 measured 25 to 40 ms for one field list,
  and these files have 0.4 structs for each route. So about half of the cost is the field lists, which the route does not add: the struct pays
  it once in each file that uses it.
- Nothing here grows faster than the number of routes. No template takes the list of all routes (TL-06).

Not measured: GCC, an optimised build, and the memory of the compiler. The job that builds the library measures those (BLD-01).

## 3. How a struct becomes JSON

Not tried again. Trial 1 (`trials/descriptions`) walked the table of a field list for JSON, with Glaze behind our own source file, on the four
compilers: 3.3 µs to read an order of 1 KB, and 25 to 40 ms of compile time for each described type. The headers of the foundation kept that
form: `jumper::detail::shape_of<T>()` gives the table, and `mark_of<T>()` the mark of the list. `<jumper/json/json.hpp>` uses exactly those two,
and it compiles against the signed `describe.hpp` on the four compilers. A member whose name in the text is not the
camelCase of the C++ name needs `json_name` (D-66).

## 4. Which compiler warns about a dropped result (round 2)

`dropped/` holds five lines that drop a result, against the real headers. `jumper::Request`, `jumper::Response` and `jumper::Problem` are
`[[nodiscard]]` classes, the constructors of `jumper::Problem` and the calls `send` and `get` of the plain client carry the attribute too.
`bash trials/web-routes/dropped/warnings.sh` prints the first line of each compiler.

| The line | Clang 21.1.8 | GCC 14.4 | GCC 15.3 | MSVC 19.52 |
|---|---|---|---|---|
| `http.send(request);` with the plain client | warns | warns | warns | warns |
| `answer.with_header("location", ...);` | warns | warns | warns | warns |
| `if (closed) jumper::Problem{409, "..."};` | warns | warns, and only since the constructors carry the attribute | warns | warns |
| `co_await http.send(request);` with the awaiting client | warns | **silent** | **silent** | warns |
| `co_await http.get(url);` with the awaiting client | warns | **silent** | **silent** | warns |

**Result.** The first three are wrong uses in `examples/wrong`, and the build refuses them on every compiler. GCC gives no warning for the
dropped result of a `co_await`, whatever the type says. The place for that warning is the awaiter of `jumper::Task`, in a signed header
(D-66, need 7). Until then the comment of `jumper::AwaitingHttpClient` says that the status must be read.

## 5. Two things left out of 0.1 can come later without breaking a user (round 2)

`later/additions.py` copies the web headers, makes `Routes::route` return a handle with `time_limit(...)`, gives `jumper::Problem` a
function `with_member(name, value)`, and type-checks every example, every sketch and `later/uses.cpp` against the copy.

**Result.** 26 files checked, 0 failed, with Clang 21.1.8. A line that compiles today drops the result of `route`, so it compiles with
the handle too. D-66, section 2, has the two rows.

## 6. How the start finds a middleware that is in no chain, and reads no object of another application (round 3)

`seats/seats.cpp` is a stand-in for the container and the router, with what the check of JUMPER-WEB-0003 needs and nothing else. It holds
a component as the signed `container.hpp` does: a `void*` from `new C`, the casts of `.as<I>()`, and the address that `provide` got. It
has no class of the object. The check is the one of D-61: the constructor of the middleware notes its address in a list of the process
and in the scope that the container opens around `make`, and the start compares addresses.

`seats/run.sh` builds it with a thread sanitizer and runs it. Clang 21.1.8 in the lane, and without the sanitizer Clang 21.1.8 on Windows:

| The program | The check says |
|---|---|
| A middleware that holds another one, as a member and by pointer | starts |
| The forgotten `.as<Middleware>()` | refused, names `Login` |
| Forgotten, and the middleware is the second base | refused |
| `replace<Login>(fake)` alone | refused, names the `replace` |
| `replace<Login>(fake)` and `provide<Middleware>(fake)` | starts |
| `provide<Login>(login)`, built on one thread and started on another | refused, names the `provide` |
| A fake that a fixture built and gave to nobody; an object that only the second of two applications was given | both start |
| Forgotten, and the making function built the object on another thread | refused |
| Given with `provide`, and the middleware is the second base | **starts: not found** |
| The making function returns a derived class, and neither the middleware nor the class in `add<...>` is at its start | **starts: not found** |
| A component that is no middleware, with one as its first member | **refused: a false alarm** |
| Two applications on two threads, 2000 starts each, beside a thread that builds and destroys middlewares of nobody | each start gives the expected answer, and the thread sanitizer reports nothing |

The same file with `-DWALK` does what the review of round 2 tried: it asks every living middleware of the process for its whole object.
The thread sanitizer stops that one at once: `data race on vptr (ctor/dtor vs virtual call)`. So the run can fail, and it tells the two
ways apart.

**Result.** The rule of D-61 can be kept with no look at an object of another application. The three rows in bold are what the header
names as not found, and as refused without a mistake. With the layout of Visual Studio, the second of them is found: that compiler puts a
base with virtual functions before one without, so the row uses a base that has one.

## 7. The start asks each object for its class (issue #2)

Section 6 leaves two forms that slip through. `seats/asked.cpp` closes them. It compiles against the real `container.hpp`, `app.hpp` and
`web.hpp`, with a stand-in for the library behind them. Each row that a module or a host writes holds a function that finds the middleware
in the object. `seats/asked.sh` runs it with an address sanitizer, and once more with nobody asking, where 14 of the cases must fail.
GCC 14.4 and Clang 21.1.8 in the lanes, and Visual Studio 2026 (19.52) by hand:

| The program | Section 6 | Now |
|---|---|---|
| Given with `provide` or `replace`, and the middleware is a later base | starts: not found | refused |
| The making function returns a derived class, or built the object on another thread, and the middleware is a later base | starts: not found | refused |
| A component that is no middleware, with one as its first member | refused: a false alarm | starts |
| Given or made as a class that says nothing about a middleware, and it is one | not tried | refused |
| The object comes from a library without run-time type information | not tried | starts: it cannot be asked |
| Given as a class without a virtual function | not tried | starts: it cannot be asked |
| Given as a class that is no middleware, and the class of the object is one twice, or has it or the class in the brackets as a base class that is not public | not tried | starts: not found |
| Made as a middleware that is in the chain, and the object holds a second one as a base class | not tried | starts: the second one is not found |

**Two things that only a run showed.** Visual Studio gives an empty base class one address in a `static_cast` and the next one in a
`dynamic_cast`, so `jumper_collected` has a virtual destructor. A `dynamic_cast` of an object without run-time type information ends the process on GCC and
Clang, so the header looks first.

**The cost,** with Clang 21.1.8 on Windows, `-O2`, five runs each, for a file with 100 of a kind:

| 100 of | Compile time before, after (middle run) | Object file, for each one |
|---|---|---|
| `add<C>()` | 2.13 s, 2.04 s | 9 bytes more |
| `add<C>().as<jumper::Middleware>()` | 2.32 s, 2.50 s | 167 bytes less |
| `provide<C>(object)`, C with a virtual function | 1.93 s, 2.02 s | 332 bytes more |
| Only the includes | 1.52 s, 1.54 s | nothing |

A `jumper::Middleware` is 16 bytes smaller, because the member `seat_` is gone. At the start, each row costs at most one call. Nothing runs for a request.
