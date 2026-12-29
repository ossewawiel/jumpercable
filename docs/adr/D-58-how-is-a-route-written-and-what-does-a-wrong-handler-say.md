# D-58. How is a route written, and what does a wrong handler say?

Proposed 2026-12-28 by the designer of issue #14, stage 2. Changed in round 2 the same day, after a critic and a newcomer tested the headers. Closed in part on 2026-12-29:
only the points directly under the owner's answer. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-29:** "Yes to all seven design questions as you recommend them", and the signature of the headers.

- In 0.1, `--jumper-check` does not see two routes with one method and one path. The start reports them, before the port opens.

The rest of this record is the proposal. Only the points above are decided.

- **The proposal.** A route is a template argument, and its handler is a member function of a component:

  ```cpp
  void api(jumper::Registry& app) {
      app.add<OrderApi>(jumper::deps<shop::Orders>{});
      jumper::routes(app, [](jumper::Routes<OrderApi>& r) {
          r.route<"GET /orders/{id}">(&OrderApi::find);     // std::optional<shop::Order> find(long long id)
          r.route<"POST /orders">(&OrderApi::place);        // jumper::Response place(NewOrder order)
      });
  }
  ```

- **Why the route stands in the angle brackets.** Only a template argument can be read by a `static_assert`, and only a `static_assert` puts
  our sentence into the first error line on all four compilers. With the route as a function argument, the check runs in a `consteval`
  constructor, and the first line is the compiler's own: "call to consteval function ... is not a constant expression". The contract asks for
  a message that names the parameter (WEB-01), and an agent reads the first line.
- **Why the method stands in the text.** `GET /orders/{id}` is the line that a log, a trace and `jumper::Context::current().name()` show
  (CTX-06). One function takes every method, so there is no function with the name of a C++ keyword: `delete`. The guess
  `r.get("/orders/{id}", &OrderApi::find)` gets a sentence that shows the form (AG-07).
- **Why the handler is a member function.** A route then needs no lambda, no capture and no global. The component is built by the container
  as every other one, and a test replaces what it needs. A domain class is routed as it stands, without a jumper include (P-02): sketch 1.
- **Why `jumper::routes` takes a lambda that captures nothing.** The signed container has no row for routes. `jumper::routes` is written with
  its public names only: it adds one component, `detail::route_set`, whose making function needs the component C and runs the lambda.
  The container accepts a making function that captures nothing, so the lambda must capture nothing. The router takes every such set with
  `jumper::All`. Nothing in the signed header changes. Round 2 moved the class into `detail`: no user names it.
- **Routes without the web starter stop the start.** A newcomer left `jumper::starters::web` out of `main`: the program started, and
  nothing listened. The route set now also needs `detail::web_starter`, a component of that starter that needs nothing itself. Without the
  starter the start and `--jumper-check` report JUMPER-CTR-0001, a missing component, wanted at the line of `jumper::routes`. *The cost:* a
  test that lists a module with routes lists the web starter too, or leaves the module out.
- **What the compiler checks**, each with one sentence (`examples/wrong/route_*.cpp`, `routes_lambda_*.cpp`): the method and the form of the
  path; a parameter in braces that is not a whole part; a handler of another class; a parameter that nothing can fill, such as a
  `std::string_view` or a struct without a field list; an answer that cannot be written; two bodies; and the count of values against the count
  of parameters in braces, in both directions. Round 2 added four: a body on a GET route, where the author meant `jumper::Query<T>`; one
  name twice in the braces of one route, which Spring refuses too; a struct inside a struct of `jumper::Query`, which was a fault of the
  start before; and an enum field, whose sentence in the signed `describe.hpp` names neither the enum nor what to write. A member function
  with `&` at its end is accepted now. `r.put(...)` and `r.patch(...)` have the sentence of `r.get(...)`.
- **A sentence names what to write.** A critic found two first lines that misled. A `std::string body` on a POST route said "the 2nd
  std::string has no parameter in braces" and never named `jumper::Request`. A handler that returns a `std::string` listed the types and
  not the line to write. Both sentences now end with that line. The three sentences for a value too many are one sentence: no rule says
  which of the values is the one too many, so the sentence no longer guesses "the last".
- **Where the first line stays the compiler's own.** An overloaded handler, a route in a constant, and a private handler. C++ gives a
  template no way to catch the first two. The comment of `route` names them.
- **One check that jumper-async cannot make.** An awaiting function may take `Order&`, because a component arrives that way (D-48). In a
  handler that reference would point at a value of the request, which is gone when the task runs. The header refuses it:
  `examples/wrong/awaiting_handler_with_a_value_by_reference.cpp`. A newcomer found it by trying.
- **What the message cannot do.** It names the parameter by its place: "the 2nd parameter in braces". C++20 cannot put a computed text into a
  `static_assert`. The trial put the name into a template argument: GCC and Clang print it, and MSVC prints the letters as numbers. The note
  after the first line shows the route and the user's line on every compiler.
- **What the compiler does not check.** It matches by count and order, and not by name: `"GET /a/{x}/b/{y}"` with `f(long long y, long long x)`
  compiles, and fills `y` with the first part. A handler has no names that a template can read. Two routes with one path are found at the
  start, and not by the compiler, because they may stand in two files.
- **Measured on Clang 21.1.8, GCC 14.4, GCC 15.3 and MSVC 19.52** (`trials/web-routes`): the first error line of the three forms; and the compile
  time on Clang and MSVC: about 5 to 10 ms for a route whose form the file has seen, and 33 to 55 ms for one with a new form and new structs,
  of which about half is the field lists. The include costs 0.2 s more than `<jumper/async/async.hpp>`.
- **The cost if we are wrong.** The form `r.route<"...">(...)` is in every service. Changing it later changes every route line, though a
  script can do that. A generic lambda, `[](auto& r)`, does not work, because C++ then wants `r.template route<...>`: the header refuses it
  with a sentence that shows the type to write.
- **What would reopen it.** C++26 in the compilers of TL-01, which allows a computed message. An agent in the thin slice (job #17) that writes
  the argument form more than once in spite of the sentence. A need for routes that are known only while the program runs.
- **Decided: `--jumper-check` stays blind to two routes with one path in 0.1.** The routes are known when their component is built, and the
  check builds nothing. It sees a missing component and a missing web starter. Two routes with one path stop the start instead, before
  the port opens (WEB-02 holds). *The cost if we are wrong:* CLI-02 is served in part. If routes count as wiring, the signed
  `container.hpp` needs a row that carries data before 0.1 (D-66, need 3).
- **Decided here as a proposal, with no question.** The route stands in the angle brackets. WEB-01 and trial 7 answer it: with the other
  form the first error line is the compiler's own on all four compilers, and the contract asks for a message that names the parameter.
- **Rows for the map:** `@GetMapping` and its siblings; a handler in a lambda; `@RequestMapping` on a class.
- **Where it shows:** `libs/web/include/jumper/web/web.hpp` (`Routes`, `routes`), `libs/web/include/jumper/web/detail/route.hpp`
  (`read_route`, `values_match_braces`, `add_checked`, `route_set`), `examples/serve-routes.cpp`, `examples/wrong/route_*.cpp`, `trials/web-routes/README.md`.
