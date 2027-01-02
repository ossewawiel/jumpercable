# D-66. What is not in the web headers, and what do they need from the foundation?

Proposed 2026-12-28 by the designer of issue #14, stage 2. Changed in round 2 the same day, after a critic and a newcomer tested the headers. Changed in round 3, after their second reports. Closed in part on 2026-12-29:
only the points directly under the owner's answer. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-29:** "Yes to all seven design questions as you recommend them", and the signature of the headers.

- `describe.hpp` has the option `json_name{"event_id"}` and refuses a name that JSON cannot carry, and the example in `context.hpp` changed. The
  owner signed these changes to signed headers.
- The four rules of section 4 stay, and their four cases move to the judge's list of stricter answers.

The rest of this record is the proposal. Only the points above are decided.

Stage 2 gives three headers: `<jumper/web/web.hpp>`, `<jumper/http/http.hpp>` and `<jumper/json/json.hpp>`. Each name in them has an example,
a sketch or a contract behind it. What follows is left out on purpose. Each row says what a user does today and what it costs to add the thing
later. Every row is an addition, unless the row says otherwise.

## 1. Outside 0.1 by the programme: no type, and why the design does not block it

| Left out | Why the design does not block it | What it costs to add later |
|---|---|---|
| HTTP/2, and its half of WEB-08 | A handler and a middleware see a `Request` and a `Response`, and nothing of a connection. "One task for each connection" is a sentence about the HTTP/1.1 server, in the comment of the server | A second protocol inside jumper-http. The limits get a row for streams. One function owns tasks that it cannot count: D-56 keeps the design of `jumper::TaskGroup` for that |
| OpenAPI (WEB-09) | The router has every route as data: its line, where it was written, and the field list of its query. The body and the answer have field lists too | Two more pointers in `detail::route`, which is no public name, and a walk of the tables. A handler that returns `jumper::Response` has no answer type to show: such a route needs a way to say it |
| Web sockets | Nothing takes the place that they need. A route kind of its own, and a public interface for a connection that stays (D-65) | A new function on `jumper::Routes`, a new module, and the question of D-65 |
| Security | A login is a middleware that gives the request an identity (D-61), and `examples/run-code-around-every-request.cpp` checks a token that way. A rule on one route is an `if` in its handler today | jumper-security adds rules. If a rule must stand on the route line, `route` gets a second argument or returns a handle |
| TLS | `Request::scheme()` is there already, and the client names the refusal of `https://` | jumper-net, with a TLS library, and settings under `server.ssl`, which are Spring's names |

## 2. Left out of the three headers

| Left out | What a user does today | What it costs to add later |
|---|---|---|
| A time limit for one route | One limit holds for every route: `server.request-timeout`. A newcomer needed 25s for one report. A nearer limit for a part of the work is `jumper::with_timeout`, which gives 504. A longer one for one route means raising the limit for all, and a middleware that gives every other route a nearer one by comparing `jumper::Context::current().name()` with a text | `r.route<...>(&Api::slow).time_limit(25s)`: `route` returns a handle in place of nothing. `trials/web-routes/later` makes that change in a copy of the header and type-checks every example and sketch against it: 26 files, 0 failed. A line that compiles today drops the result, and still compiles. One form breaks: a function that lists routes and returns what `route` gives, `[](jumper::Routes<A>& r) { return r.route<"GET /a">(&A::a); }`, compiles today and fails with the handle. So `detail::routed` must then also accept a function that returns the handle. The same handle can carry "no login for this route", which today is also a comparison of texts |
| A member of the user's own in a problem, such as the address of the thing that is in the way | `jumper::Problem{409}.response().with_header("location", ...)`, or a `jumper::Response` with a body that the handler wrote. That one has no `failure()`, so a handler that wants the rollback too throws a plain problem and loses the member | `Problem::with_member(name, value)`: one more function on a class whose state is behind a pointer. The same trial adds it: no line of a user changes |
| A header on a `jumper::Problem`, also on one that is thrown: `location`, `retry-after`, `www-authenticate` | An answer that is returned: `co_return jumper::Problem{401}.response().with_header("www-authenticate", "Bearer");`, as the login of `examples/run-code-around-every-request.cpp` does. It keeps the problem as its `failure()`. A problem that is thrown, or that a `jumper::Result` holds, carries no header: a middleware adds it after `next`, by the status of the answer. A 401 must carry `www-authenticate` (RFC 9110, 15.5.2, with the field of 11.6.1), so today a 401 is returned and not thrown, or a middleware completes it. *The cost:* a handler that returns a struct cannot answer 401 or 409 with a header by itself | `Problem::with_header(name, value) const`: one more function on a class whose state is behind a pointer. No line of a user changes |
| An empty `std::optional` that is left out, in place of `null` | It is written as `null` (D-62). For a receiver that refuses `null`, the handler writes the body by hand, or uses a second struct without the field. *The cost:* the first called service with a strict schema | An option on the field, such as `omit_empty`, in the signed `describe.hpp`, beside `secret`: D-89 proposes it. The default stays `null`, and the reader already takes absent and `null` as the same. No line of a user changes, and every reader of a field list honours one more option |
| A sentence of our own for an enum inside a struct that is inside another. A time was in this row too, until D-83 made it a kind of field | For a field of the outermost struct, the compiler says what to write (D-62). One level down it says "this type has no field list", which is the sentence of `describe.hpp`, and names neither the enum nor the text to use in its place. *The cost:* one puzzled reader for each such field | Two ways. A line before that sentence in `make_shape`, in the signed `describe.hpp`. Or a walk in `json.hpp` into the structs inside, as round 3 added for names (`detail::json_names`). Both change a message of the compiler and no program |
| A rule for a fixed set of words: `field<&Event::kind>(one_of("paid", "refunded"))`. Both newcomers asked for it | A `std::string` that the handler checks. Its fault comes in a second answer, after the faults that the library found, unless the handler builds the list `errors` itself with `Problem::with_error` | One more rule in the signed `describe.hpp`, and a place for the words in `detail::field_rule`, which holds one number today. Every reader of rules honours it: JSON, the query, the settings. No line of a user changes. It goes with need 2 below: an enum as a word on the wire serves the same use |
| A handler that is a lambda or a free function, and a decorator on a route, such as `transaction(db, f)` | A member function. A decorator is called inside the handler, or is a middleware | One more accepted form of the argument of `route`. Trial 5 showed that a decorator fits in a route |
| A group of routes under one prefix | The prefix is written in each route. A typing mistake shows as a 404 in the first test | A second template argument of `jumper::Routes`, or a function `under<"/api/v1">` |
| A parameter that takes the rest of the path, a pattern for one part, an optional slash at the end | A route for each form. `/files/a/b/c` cannot be served | More grammar in `detail::read_route`, and more rules for "which route wins". WEB-03 then needs Spring's full order |
| A condition on routes: `.when(...)` | `jumper::routes` returns nothing. A component under a condition cannot have routes: the start then fails with a missing component, and the fault names the condition. The handler class is added without a condition, and asks its settings | `routes` returns what `add` returns. No caller of today notices |
| A header or a cookie as a typed parameter | The handler takes `jumper::Request` and reads it | One more row in the table of D-59 |
| A body that is a form, a multipart upload, or read in parts; an answer that is written in parts (a large download, server-sent events) | The whole body is a `std::string`, under the body limit. A larger upload is not possible | A second body type and a second answer type. The largest gap for real services after TLS |
| Other formats than JSON by negotiation | A `jumper::Response` with a body that the handler wrote: sketch 5 answers in CSV | A set of writers that the router asks |
| CORS, compression, caching headers, static files | A middleware for CORS: it sees the OPTIONS request before the router answers it. The others are a proxy's work | One middleware each, in a starter |
| A plain middleware | An awaiting one (D-61) | One base class |
| Two header lines with one name, such as two `set-cookie` | One line for each name. 0.1 has no cookies | A function `with_added_header` |
| The names of the members of a `jumper::Json` object | A member is found by a name that the caller knows | Functions on one class |
| The sentences of `detail` | A test reads `status` and `errors` (D-60) | Nothing in a header |
| Writing through `jumper::Json`, and walking the members of an object | A struct with a field list. A free form is written by hand | Functions on one class |
| A test client, a slice helper, a fake server for outgoing calls | Eight lines with the real client on a free port (D-63). A fake of a called service is a second application in the test | jumper-test, on these headers |
| A header that tells the called service how much time is left | The call ends at the caller's limit, and the called service learns it when the connection closes (D-63) | One header on the wire, when there is a standard to follow |
| For the client: TLS, a base address, connections that are used again, redirects, retries, a typed client | Full addresses, and a connection for each call (D-63). A retry is a decorator of the caller | Settings and a small class. TLS as above. Reuse needs a rule for an answer that is badly framed, and for a connection that closes while it is idle |
| A second port for probes | No answer during the startup tasks (D-64) | A second `jumper::HttpServer` under a tag, in jumper-ops |
| `jumper routes`, and route faults in `jumper check` | The start reports them, before the port opens (D-58) | See need 3 below |
| A public jumper-net | D-65 | D-65 |

## 3. What the three headers need from the foundation

The owner signed the headers of the first half at e73c3d8. These are the places where stage 2 had to go around one. Each is a change to
a signed header, so each is the owner's to grant. The owner granted needs 1 and 5 on 2026-12-29, and they are in the
headers. The other needs are in no header.

1. **A name on the wire that is kept as written** (`describe.hpp`).
   `named{"event_id"}` is spelled again by each reader, so JSON reads `eventId` (D-38). The first judge posts events with `event_id`,
   `employee_id` and `type`. Without the option the handler takes a `jumper::Json` and reads `event["event_id"]`: sketch 4. A newcomer who
   ported that route called it the worst experience of eight programs: one member read by hand, the rest through `from_json` on the same
   body, and the output joined from texts.
   - *The addition:* one option, `json_name{"event_id"}`: the name of the field in JSON, letter for letter. It also takes a name that is no
     C++ name, such as `@type`. Settings and SQL do not use it. Two fields of one list with one `json_name` do not compile.
   - *What changes in the header:* 24 lines. One struct, one member in each of the two rows that carry an entry, one line in the test for an
     option, one `apply`, the name in the mark of a list (so that two files with two lists are still found), one check for a name that
     comes twice, and four sentences.
   - *Tried:* `Event` with three such fields type-checks with `to_json` and as the body of a route, and every example still does.
   - *What was not chosen:* a flag "exact" beside `named`. It cannot give a name that is no C++ name, and it would fix the name for the
     settings and for SQL too, which have their own rules.
   - *Round 3 closed three holes that a critic showed, each with a file that compiled in silence.* `json_name{""}` did nothing, because
     empty means "not given". A name with bytes that are no UTF-8, from a source file saved in Windows-1252, was written as invalid JSON
     and never read back. Both no longer compile: 27 more lines check the name where the option is applied, and their
     message is the name of a function that is never defined, as the other checks of that header do it. The third hole was
     `json_name{"eventId"}` beside a field `event_id`, which JSON also spells `eventId`: one name twice in the output, and one field
     that is never read. `named` had the same hole. That check is in `json.hpp`, which knows the spelling, and needs no signed line:
     two fields of one struct with one name in JSON do not compile (D-62). `json.hpp` builds with and without the option.
   - *Wrong uses:* `examples/wrong/json_two_names_alike.cpp` for `named`, and `json_name_like_another_field.cpp` and
     `json_name_that_is_empty.cpp` for the option.
2. **Three more kinds of field** (`describe.hpp`): an enumeration that is a word on the wire, a date and a time, and a map from text to a
   value. A field is a bool, a number, a text, a duration, a struct, a list or an optional today. *Today:* a `std::string` that the handler
   checks, and no map. *Cost of not having them:* the rules for those fields live in handlers, and `errors` does not name them.
   Round 2 softens one part without the signed header: an enum field gets a sentence of our own that says what to write (D-62).
3. **A way to say something about a component before it is built** (`container.hpp`). The routes are known when their component exists,
   so `Application::check()` and `--jumper-check` cannot see two routes with one path, and no command can list the routes without building
   everything (D-58). *Asked:* a row that carries data, or a check function that runs with the wiring checks.
4. **One fact to confirm** (`app.hpp`). The router throws a `jumper::Error` with JUMPER-WEB-0001 while the application starts.
   `jumper::StartupFailed` then holds "the one constructor or start function that threw", with JUMPER-CTR-0008. *Asked:* that the faults of
   the thrown error follow it in `faults()`, so a test finds the code of the route fault as data, as `examples/test-with-a-replaced-component.cpp`
   finds a settings fault. The signed header does not say either way.
5. **One comment to repair** (`context.hpp`).
   The example of `jumper::with` read `[&] { next(request); }`. With `jumper::Next` that line starts nothing: `next` returns a task, and the
   lambda drops it. The awaiting form in `async.hpp` is right. The example is now plain code that has nothing to do with a request. Two
   lines of a comment change. *Without the change:* a reader who copies the line into a middleware lets every request pass
   without calling the handler, and the compiler warns about the dropped task only under the flags of the build.
6. **A class that is given as its interface by itself** (`container.hpp`). Not in 0.1. D-61 has the lines and the decision.
7. **A warning for a dropped `co_await`** (`async/detail/task.hpp`). GCC gives none for the result of `co_await http.get(...)`, and the
   place for the attribute is the awaiter of `jumper::Task` (D-63). Not asked for 0.1: Clang and MSVC warn.
8. **Nothing else from jumper-async.** `jumper::plain_handler`, `jumper::with`, `jumper::with_timeout` and `jumper::first` carry the server as D-54
   planned. jumper-net uses `detail::own_wait`, which is no public name (D-65).

## 4. The first judge: four rules move four cases

The judge is `tests/acceptance/timewarp`, and nobody who writes judged code may edit it (BD-02). These four rules give an answer that the
judge does not accept today. The owner agreed to each rule on 2026-12-29. The judge's
owner moves the cases to the list of stricter answers, as was done for `%2F`.

| The rule | The case | The judge expects | The headers give | Why the rule stays | The cost if we are wrong |
|---|---|---|---|---|---|
| A `;` in a path is refused (http.hpp, S5; D-64) | `route-path-parameter`: `GET /api/v1/summary;v=1?...` | 200: Tomcat cuts off `;v=1` | 400 | A proxy that guards `/admin/` lets `/admin;x/users` pass, and the server would serve `/admin/users` | A client that uses matrix parameters is refused |
| `\u0000` in a JSON text is refused (json.hpp, rule 1; D-62) | `events-database-refuses`: an employee id `E\u0000` | 500 as a problem: the database refuses it | 400 | A NUL cuts a text short in every C interface behind the service, and a 500 for what a client sent is a wrong status | A text field can never hold a NUL. No use for one is known |
| A refused value is named in `errors` (web.hpp; D-60) | `employee-object-for-text`: `"name": {"first": "A"}` | A problem with the members of Spring and no other | The same, and `errors` with the entry `name` | WEB-11 asks for every failing field, and Spring's default body names none | `errors`, `field` and `rule` are names on the wire. A client reads them, and they cannot change later |
| 406 before the handler runs, for a route that returns a struct (web.hpp; D-59) | `employee-new-accept-xml-again`: the same post again, after one that was answered 406 | 200: the first request created the employee and then got 406 | 201, when the first request changed nothing. This route answers 201, so its handler returns `jumper::Response` and must check `accept` itself before it saves. *Corrected on 2026-12-29 with the owner's yes* | A request that cannot be answered should change nothing | A client that relies on the first request having worked is surprised. Spring's order is an accident of when it looks for a writer † |

Round 2 took four other conflicts away. The 415 and the 406 carry `accept: application/json, application/*+json`, which eleven cases
expect. A body that is a list or `null` where a struct is read has no entry in `errors`, so `employee-array-body` and `employee-null-body`
agree with Spring. `instance` is the path as it was sent. An answer from 400 to 415 has a `detail`, which the judge asks for.

Round 3 made that last sentence true for the judge's stricter cases. There the judge accepts no `detail`, or the title again, and
nothing else. With a fixed sentence of our own, `history-escaped-slash`, `route-bad-escape`, `limit-header-over` and `employee-method-trace`
failed in the judge's own function. So the `detail` of such an answer may be the title again, and `instance` is left out when the server
refused the target itself or never read it whole (D-60). "Four cases move" holds with that, and not without it.

- **The cost if we are wrong** about a row of section 2: the thin slice works around it once, and the row moves into a header. About need 1:
  the first judge passes only with handlers that read their bodies by hand.
- **What would reopen it.** The thin slice, for each row that it has to work around.
- **Decided: the option, the refusal and the example,** which are needs 1 and 5 above. *The cost if we are wrong:* a signed header has one more option
  that every reader of a field list must honour.
- **Decided: the four rules of section 4 stay.** The judge's owner still has to move the cases. *The cost if we are wrong:* in the table, row by row.
- **Decided here as a proposal, with no question.** Need 2 comes with the thin slice, when the first real bodies show which kinds of
  field are missed. Need 3 comes with the command that lists routes. A time limit for one route and a member of the user's own in a
  problem wait: section 2 has the cost of each, and the trial that shows that each is an addition.
- **Where it shows:** this record. The rows of section 2 have no line in a header.
