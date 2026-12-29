# D-61. What is a middleware, and what does it see of a failure?

Proposed 2026-12-28 by the designer of issue #14, stage 2. Changed in round 2 the same day, after a critic and a newcomer tested the headers. Changed in round 3, after their second reports. Closed in part on 2026-12-29:
only the points directly under the owner's answer. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-29:** "Yes to all seven design questions as you recommend them", and the signature of the headers.

- The container does not add `.as<jumper::Middleware>()` by itself in 0.1. A forgotten one stops the start.
- **One condition:** the two rare forms that the start misses are closed in `container.hpp` before 0.1 is released. That change was not part of the
  signed headers, and it needs a signature of its own. Issue #2 made it: see "How the start finds such a component" below.

The rest of this record is the proposal. Only the points above are decided.

- **The proposal.** One interface, in one ordered chain, in place of Spring's filters and interceptors (the map already says "one ordered
  middleware chain"):

  ```cpp
  class Middleware {
  public:
      virtual ~Middleware() = default;
      virtual int order() const noexcept { return 0; }
      virtual jumper::Task<jumper::Response> handle(jumper::Request request, jumper::Next next) = 0;
  };
  ```

  A middleware is a component: `app.add<Login>(jumper::deps<Tokens>{}).as<jumper::Middleware>();`. The router takes
  `jumper::All<jumper::Middleware>` and sorts by `order()`, as D-40 asks of an interface that needs an order.
- **A login that is never called.** A newcomer wrote `app.add<Login>()` without `.as<jumper::Middleware>()`. It compiled, the class was
  built and never called, and every route was open. It is the most dangerous finding of round 1. The same hole has a second door:
  `app.replace<Login>(fake)` leaves the listed component out with every interface that it gave, so the fake is in no chain either.
  - *The rule.* The start checks this before the port opens: every component of this
    application whose class derives from `jumper::Middleware`, built by it or given with `provide` or `replace`, must be in the chain.
    A middleware that another one holds as a member is no component, and neither is an object that a test built and gave to nobody.
    `Application::check()` builds nothing, and does not see it. The header says so at the code JUMPER-WEB-0003.
  - *How the start finds such a component (issue #2).* The container holds a component as a `void*`, with no class. So the header writes
    down, while it still knows the class, how to find a middleware in that object. `jumper::Middleware` has a base class
    `jumper::detail::jumper_collected`, and each row of `add`, `provide` and `replace` holds one function, or null:
    1. The class in the brackets derives from `jumper_collected`: the compiler knows the place, and the function is a `static_cast`.
    2. The object may be of a derived class, because a function made it as a `std::unique_ptr` or the caller gave it, and the class in the
       brackets has a virtual function: the function asks the object, with a `dynamic_cast`.
    3. Else the row holds null: the object can hold no middleware, or nothing can tell.
    The start calls the function for each object of this application. What it finds must be in the `jumper::All<jumper::Middleware>` of
    the router. A middleware that is not stops the start, with JUMPER-WEB-0003 and the class in the brackets.
    So no list of the process is needed, no lock, and no look at an object of another application. The order of the base classes, a
    virtual base and the thread that built the object make no difference. `web.hpp` lost the member `seat_`.
  - *What this asks of a user.* `provide` and `replace` need the header of the class in the brackets, because a declared class shows no base
    classes. They need run-time type information when that class has a virtual function, and so does a making function that returns a
    `std::unique_ptr`. That is the default of every compiler, and a `static_assert` says so in a file without it. When the
    class in the brackets has `jumper::Middleware` twice, or as a base class that is not public, the line does not compile: the start could not reach it.
  - *An object from a library that was built with `-fno-rtti` or `/GR-`.* Its class cannot answer. A bare `dynamic_cast` ends the process
    on GCC and Clang, and throws with Visual Studio. So the header looks first, or catches, and the row then finds nothing. When the class in the brackets has
    its virtual table in such a library, GCC and Clang do not link the program: "undefined reference to typeinfo". The comment of
    `provide` says what to do.
  - *What it does not find.* A middleware behind a class in the brackets that is no middleware itself, when that class has no virtual
    function, when the object cannot answer, or when the class of the object has `jumper::Middleware` as a base class twice, or has it or
    the class in the brackets as a base class that is not public. And when the class in the brackets is a middleware, a second middleware in
    the same object. The code JUMPER-WEB-0003 names them. `asked.cpp` holds each one.
  - *Shown by a program that runs:* `trials/web-routes/seats/asked.cpp`, against the real headers, on GCC 14, Clang 21 and Visual Studio 2026. The
    two forms, which `seats.cpp` shows slipping through the way of round 3, are refused.
  - *One interface can use it.* A class with two different `jumper_collected` base classes would not compile. A second interface that
    needs the check gets a type argument here first.
  - *What round 3 did, and why it went.* The constructor of `jumper::Middleware` noted its address in a list of the process and in a scope
    around each `make`, and the start compared addresses. It changed no signed header. It missed both forms, because the address of a later
    base class is not the address that the container holds. It refused a component whose first member is a middleware, which is no mistake.
  - *What round 2 did, and why it went.* It checked by thread: every living middleware that was built on the starting thread had to be
    in a chain. That refused a middleware that holds another one, a host with two applications, and a fixture with a fake that it did
    not use. It missed an object given with `provide` when another thread starts the application.
  - *What no check of this kind can do.* It is one check for one interface: every later interface that is collected with `jumper::All`
    has the same hole until it uses `jumper_collected`.
  - *What was tried and not taken.* A function `jumper::middleware<M>(app, deps)` does not refuse `app.add<Login>()`. A base class that
    takes a component of the web starter in its constructor makes the mistake impossible to write, and costs one more parameter in every
    middleware, and a fake that a test can no longer build before the application exists. A base class with one more pure function that
    only a wrapper implements gives the container's sentence "an abstract class cannot be built", which misleads.
  - *The lines for the signed `container.hpp`, to take the mistake away at the root.* A base class says once what it is given
    as, and `add` does the rest. In `detail`, before `add_component`:

    ```cpp
    // A base class may say what every class derived from it is given as: `using jumper_given_as = Middleware;`.
    template <class C> void give_as_declared(writer& to, std::size_t row) {
        if constexpr (requires { typename C::jumper_given_as; })
            to.gives(row, &identity<typename C::jumper_given_as>,
                     [](void* object) noexcept -> void* { return static_cast<typename C::jumper_given_as*>(static_cast<C*>(object)); });
    }
    ```

    and one call of it after each of the two `to.component(...)` lines in `add_component` and `add_made_component`. `jumper::Middleware`
    then gets `using jumper_given_as = Middleware;`, `app.add<Login>()` is right as it stands, `.as<jumper::Middleware>()` stays allowed,
    and JUMPER-WEB-0003 can only come from a `replace`. This is in no header.
- **Why only the awaiting form.** A middleware stands around handlers of both kinds. A plain one would hold a thread of the plain pool for
  the whole of every awaiting request, which is the cost that D-30 avoids. A middleware is written a few times in a program, by someone who
  reads this record. A call that blocks goes through `jumper::blocking`, as `examples/run-code-around-every-request.cpp` shows.
- **`next` gives an answer for a failure too.** When the handler threw, `co_await next(...)` returns the answer that the server would send,
  and `Response::failure()` holds the exception. So a middleware needs no `try` to put a header on every answer, and a transaction commits
  or rolls back by one `if`. The trial of decorators (`trials/decorators`) wrapped a callable for the same purpose: this is its form for a
  request. Only `jumper::Cancelled` leaves `next`, because after a cancellation no wait of that work succeeds (D-51).
  Round 1 said that the lines after `co_await next(...)` never run after a cancellation. The signed `async.hpp` says otherwise for code
  that nothing can interrupt: a call for a pool that has begun runs to its end, its `co_await` gives the result, and the next wait throws.
  A plain handler is such a call. The comment of `Next` now says the same in the same words.
- **What the examples had to get right.** The first draft of the transaction called `begin`, awaited `next`, and then awaited `commit` or
  `roll_back`. A client that goes away ends `next` with `jumper::Cancelled`, and neither ran: an open transaction. The example now holds a
  `Transaction` whose destructor rolls back without waiting, and awaits only the commit. That is the form that jumper-tx must offer.
- **A returned `jumper::Problem` is a failure** (D-60, TX-02). The sketch that maps domain exceptions and the example with the transaction
  both had `order()` 0. With the mapping inside, a thrown exception became a 409 without a failure, and the transaction committed. The 409
  now carries the problem as its failure, so the order of the two no longer decides. The comment still says: when the order of two
  matters, give them two numbers.
- **An answer keeps its failure through `with_header`.** Otherwise a middleware further in that adds a header would hide the failure, and
  the transaction outside would commit a failed request. `Response::failure()` says so, and so does the comment of `Middleware`.
- **The route is chosen before the chain.** So a login can read `jumper::Context::current().name()`, the log line of a blocked loop names
  the route in a middleware too (CTX-06), and a middleware runs for a 404 and a 405. The answers that the server makes itself, for a rule
  S or L of D-64, pass no middleware: the request was never read to its end.
- **The identity** is set with `jumper::with(context.with_identity(who), next(request))`, which D-51 designed for this line. Each request has
  a context of its own, so two requests never see each other's identity (CTX-02).
- **The cost if we are wrong.** A plain form is one more base class, and the router wraps it. A middleware for only some paths is an `if`
  on the route today. Both are additions.
- **What would reopen it.** jumper-security, after 0.1, if a rule needs to know the handler's parameters, which a middleware cannot see.
  A measurement that shows the cost of one task for each middleware on a hot path: the chain allocates one frame for each.
- **Decided: the container does not give a class to its interface by itself in 0.1.** The start refuses a forgotten `.as<jumper::Middleware>()`,
  and the two rare forms are closed before 0.1 is released. Issue #2 chose how. The lines for `jumper_given_as`
  above do more than that: they make `.as<jumper::Middleware>()` needless, and 0.1 goes without that.
  *The cost if we are wrong:* the mistake is found by the first start and not by `--jumper-check`, and each later interface that is
  collected with `jumper::All` needs a check of its own.
- **Decided here as a proposal, with no question.** There is no plain form of a middleware: about three are written in a program. A
  handler that returns `jumper::Response{409}` commits, as Spring commits unless an exception leaves. TX-02 answers the other half: a
  returned `jumper::Problem` and a failed `jumper::Result` roll back.
- **Rows for the map:** `Filter`, `HandlerInterceptor`, `OncePerRequestFilter`, `@ControllerAdvice`, the order of filters.
- **Where it shows:** `libs/web/include/jumper/web/web.hpp` (`Next`, `Middleware`), `libs/http/include/jumper/http/http.hpp`
  (`Response::failure`), `examples/run-code-around-every-request.cpp`, `examples/sketches/web.cpp` sketch 6.
