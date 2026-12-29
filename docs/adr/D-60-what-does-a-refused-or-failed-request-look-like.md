# D-60. What does a refused or failed request look like on the wire?

Proposed 2026-12-28 by the designer of issue #14, stage 2. Changed in round 2 the same day, after a critic and a newcomer tested the headers. Changed in round 3, after their second reports. Closed in part on 2026-12-29:
only the points directly under the owner's answer. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-29:** "Yes to all seven design questions as you recommend them", and the signature of the headers.

- Every refused value is named in the list `errors` of the answer, with the names `field` and `rule`. Those three names do not change later.

The rest of this record is the proposal. Only the points above are decided.

- **The proposal.** Every answer that the library makes for an error is `application/problem+json` (RFC 9457, WEB-05). One class carries it:
  `jumper::Problem`, with `status`, `title`, `detail`, `type`, and `errors`. A handler throws it, or returns it in a
  `jumper::Result<T, jumper::Problem>` where the caller is expected to send a wrong request (D-06).
- **The members.** `status` and `title` always. `detail` when there is one. `instance`, which the server sets to the path of the request
  as it was sent, with its escapes: a decoded path such as `/orders/a b` is no URI reference (RFC 9457, 3.1.5), and the judge compares the
  path as sent.
  `type` only when one was given, as Spring leaves out `about:blank`. `errors` only when a value was refused: a list of objects with `field`
  and `rule`. D-36 found the first four in Spring's answers, and the first judge compares them.
- **`errors` is ours (WEB-11).** RFC 9457 allows members of our own. An entry is `{"field":"lines[0].quantity","rule":"at_least(1)"}`: the
  field as JSON writes it, and the rule as the field list writes it. It never holds the value that was sent, so a password that breaks a rule
  is not sent back. A client shows a message of its own for the rule: we send no sentence for people that a client would have to take apart.
- **What a client never sees.** An exception that is no `jumper::Problem` gives 500 with `status`, `title` and `instance`, and nothing else.
  Its text goes to the log, once, at the level error, under the context of the request, so the log line carries the trace. A
  `jumper::Problem` is written as the handler made it: the header says so in the class comment, because that text is the handler's promise
  and not ours.
- **Statuses that the library chooses.**

  | What happened | Status |
  |---|---|
  | A value of the path, the query or the body was refused; the body is no JSON | 400 |
  | No route has the path | 404 |
  | The path has routes, and none for the method | 405, with `allow` |
  | The route returns JSON, and the client admits none | 406 |
  | The route reads a body, and the content type is no JSON | 415 |
  | A `jumper::Error` with JUMPER-BASE-0004 left the handler: `jumper::DeadlineExceeded`, also as the error of a Result | 504 |
  | The plain pool is full (JUMPER-ASYNC-0006); the limit of the request is over (D-64) | 503 |
  | Any other exception | 500 |

- **The lines that decide what leaks** (the owner signs them, D-09): `web.hpp`, "What a failure gives", and the comment of `Problem::Invalid`.
  The test for both: send a request that makes a handler throw a text with a file path, a type name and a SQL statement, and search every
  byte of the answer, the headers included, for them. The judge already does this for the first application (`tests/acceptance/README.md`).
- **`jumper::Problem{400, error}` copies two details and nothing else.** An error of the settings carries a value, and an error of a call
  carries a host. Only `field` and `rule` go into `errors`, and the reason of the error is not sent.
- **A problem converts to a `jumper::Response`, and that answer has the problem as its `failure()`.** A newcomer wrote
  `co_return jumper::Problem{401};` in a middleware, and the compiler answered from inside the task. The conversion makes that guess work
  (AG-07). Round 1 said that such an answer has no failure. Then `return jumper::Problem{409};` committed a transaction from a handler that
  returns `jumper::Response`, and rolled back from one that returns a `jumper::Result`. TX-02 says that any returned error rolls back. So a
  returned problem counts as thrown. To answer 409 and keep the work, a handler returns `jumper::Response{409}`.
- **Every answer of the library from 400 up is a problem,** also the 404, 405, 406, 415 and 503, and the refusals of the server. From 400
  to 415 it has a `detail`: a fixed text for each cause, which may be the title again. The judge asks for a `detail` that is not empty
  wherever Spring sends a problem. Where WEB-05 is stricter than Spring, it accepts no `detail`, or the title again, and nothing else
  (`problem_fault` in `tests/acceptance/compare.py`).
- **Round 3: two promises that could not be kept.** Round 2 said that every such answer has `instance` and one fixed sentence.
  - *`instance`.* A 408 or a 414 can come before the server has a path. For `GET /\xff` the path as sent is no UTF-8, and the body would
    be no JSON (RFC 8259, 8.1). So `instance` is left out when the server refused the target itself, or never read it whole.
  - *`detail`.* A critic ran the judge's own `problem_fault` with a fixed sentence: `history-escaped-slash`, `route-bad-escape`,
    `limit-header-over` and `employee-method-trace` fail. With the title again, all four pass. So the text may be the title.
- **A dropped problem warns.** `if (...) jumper::Problem{404};` without `throw` compiled in silence. The class and its constructors are
  `[[nodiscard]]`: Clang, GCC 14, GCC 15 and MSVC all refuse the line under the flags of the build (`examples/wrong/problem_without_throw.cpp`).
- **No member of the user's own in 0.1.** D-66, section 2, has the cost, the way around, and the trial that shows it can be added.
- **The wording of `detail` is not promised.** The map already says that it is ours. The header promises no sentence, so a test reads
  `status` and `errors`. The builder of jumper-web chooses the sentences, and the first judge shows where Spring's own text is compared.
- **The cost if we are wrong.** `errors` is a name on the wire that clients will read. Renaming it later breaks them. Spring has no fixed
  name for this list, so there is nothing to follow.
- **What would reopen it.** A client library in common use that expects another name for the list. A need for a code in each entry.
- **Decided with D-66, section 4:** `errors` as an extra member for the judge, and the three names `errors`, `field` and `rule`, which clients
  will read and which cannot change later.
- **Decided here as a proposal, with no question.** A `jumper::DeadlineExceeded` that leaves a handler is 504: a slow neighbour is no
  fault of the program. *The cost if wrong:* a dashboard counts it under another number.
- **Rows for the map:** `ProblemDetail`, `ErrorResponseException`, `@ExceptionHandler`, `@ResponseStatus`, `MethodArgumentNotValidException`.
- **Where it shows:** `libs/web/include/jumper/web/web.hpp` (`Problem`, "What a failure gives"), `examples/refuse-a-request.cpp`,
  `examples/test-a-route.cpp`, `examples/sketches/web.cpp` sketches 6 and 8.
