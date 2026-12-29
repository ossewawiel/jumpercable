# D-59. What does a handler take and return, and what becomes of a value that a stranger sent?

Proposed 2026-12-28 by the designer of issue #14, stage 2. Changed in round 2 the same day, after a critic and a newcomer tested the headers. Closed in part on 2026-12-29:
only the points directly under the owner's answer. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-29:** "Yes to all seven design questions as you recommend them", and the signature of the headers.

- A request that cannot be answered in a format that its caller accepts gets 406 before the handler runs, and changes nothing. This holds for a
  route that returns a struct with a field list or a `std::vector` of one, also inside a `std::optional`, a `jumper::Result` or a `jumper::Task`. *Corrected on 2026-12-29 with the owner's yes:* the first wording promised it for every route, and the signed `web.hpp`
  does not. For a handler that returns `jumper::Response` the library does not look at `accept`: the handler checks it before it changes anything,
  or sends JSON to everybody.

The rest of this record is the proposal. Only the points above are decided.

- **The proposal.** The type of a parameter says where its value comes from. There is no annotation and no name to repeat.

  | The handler takes | It is filled from |
  |---|---|
  | `std::string`, or a whole number | The parameters in braces of the route, in their order |
  | A struct with a field list, or a `std::vector` of one | The JSON body, at most one |
  | `jumper::Query<T>` | The query, through the field list of T |
  | `jumper::Request` | The request itself: a header, a body that is no JSON |
  | `jumper::Json` | A JSON body whose form no struct can give |

  | The handler returns | The client gets |
  |---|---|
  | Nothing | 204 |
  | A struct with a field list, or a `std::vector` of one | 200 with JSON |
  | A `std::optional` of those | 200, or 404 |
  | `jumper::Response` | That answer |
  | `jumper::Result<T, E>`, E an exception | The answer of the T, or what `throw` of the E gives (D-06). `jumper::Result<void, E>` is 204 |
  | `jumper::Task<T>` of those | The same, from an awaiting handler (D-30) |

- **Plain and awaiting look the same.** The route line is the same. The handler returns `Order` or `jumper::Task<Order>`. A plain handler runs
  on the plain pool through `jumper::plain_handler`, and its values are read on that thread, so a large body does not hold up an event loop.
  An awaiting handler runs on the event loop of its request, and jumper-async checks its parameters: a reference does not compile
  (`examples/wrong/awaiting_handler_with_a_reference.cpp`).
- **Every value is read before the handler runs, and every fault is found.** A part of the path that is no number, a query value that breaks a
  rule and three wrong fields of the body are one answer: 400, with one entry for each (WEB-11). The handler does not run. Nothing is thrown
  for what a client sent (TL-15): the reading functions keep the faults, and the answer is built from them.
- **The lines that decide the safety of what a handler receives** (the owner signs them, D-09):
  1. `web.hpp`, "What a handler takes": a value that failed never reaches the handler, and a number that does not fit its type is a fault
     and never wraps around. `detail::take` passes the least and the most of the type to the reader.
  2. `web.hpp`, "Which route answers": a request matches letter for letter. No part is matched after a second decoding, and the server has
     refused `%2F`, `%5C`, `%00` and a bad escape before (D-64, rule S5). A part that is `.` or `..` matches nothing.
  3. `web.hpp`, the 415 rule: a body is read as JSON only under a JSON content type. So a form that a browser of another site posts, which
     cannot set that type without a preflight, is not read as a body.
  4. `web.hpp`, `Query`: a name that no field has is ignored, and several values for one name are joined, so no value silently wins.
     A parameter without a value is a fault for a number, also in a `std::optional`, and is never read as "absent".
  5. `web.hpp`, the forms of a number, of a JSON content type and of an `accept` header that admits JSON. Each is written out, so
     that two builders cannot read it in two ways: `+7` is no number, `application/json; charset=x` is JSON, `q=0` admits nothing.
- **Round 2: what the text now says.** The checks of one request come in the order 404, 405, 415, 406, 400. Each 415 and 406 carries
  `accept: application/json, application/*+json`, which eleven cases of the first judge expect. A handler that returns a `jumper::Response`
  is asked nothing about `accept`. A body whose outermost value is of the wrong kind is refused whole, with no entry in `errors`: two judge
  cases then agree with Spring. A struct inside a struct of `jumper::Query` does not compile. A plain handler is told to call
  `jumper::Context::current().check()`, because nothing interrupts it. `jumper::Result<void, E>` was refused with a sentence that said
  "a Result holds a value": the signed `result.hpp` has that type for a command, so it is 204 now.
- **One object, many requests.** A handler class is one component, and its handlers run on several threads at once. The header says so
  where it says where a handler runs. Spring's controllers are the same, and the map needs no row.
- **What differs from Spring, and why.**
  - Spring answers 406 after the handler has run, when it finds no way to write the result. Here a route that returns a struct answers 406
    before the handler runs, so a request that cannot be answered changes nothing. † One judge case moves, when its handler checks
    `accept` itself: D-66, section 4.
  - Spring reads a list parameter from `a,b` in one value. Here a list takes one item for each time the name comes, and a comma stays in the
    value. A value with a comma is then never split in two. †
  - A whole number in the path that does not fit is 400 in both.
- **The cost if we are wrong.** A second body form (a form post, a multipart upload) is one more row in the first table. A handler that wants
  a header as a typed value takes `jumper::Request` today. Changing where `std::string` comes from would change the meaning of existing
  handlers, so that row cannot change after 0.1.
- **What would reopen it.** A handler in the thin slice that needs a text from the query so often that `jumper::Query<T>` is a burden. An
  upload larger than the body limit, which needs a body that is read in parts.
- **Decided with D-66, section 4:** the 406 before the handler, which moves a judge case.
- **Decided here as a proposal, with no question.** The type says where a value comes from, and a `std::string` always comes from the
  path. *The cost if wrong:* a wrapper for each source, `jumper::Path<long long> id`, which is longer in every handler.
- **Rows for the map:** `@PathVariable`, `@RequestBody`, `@RequestParam`, `@ModelAttribute`, the order of 406, list parameters with commas,
  `ResponseEntity`, `Optional` as a return value.
- **Where it shows:** `libs/web/include/jumper/web/web.hpp` (the top, `Query`), `libs/web/include/jumper/web/detail/route.hpp` (`taken`,
  `take`, `answer_of`),
  `examples/serve-routes.cpp`, `examples/sketches/web.cpp` sketches 2 to 5.
