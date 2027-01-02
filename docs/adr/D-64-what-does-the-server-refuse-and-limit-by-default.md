# D-64. What does the server refuse and limit by default?

Proposed 2026-12-28 by the designer of issue #14, stage 2. Changed in round 2 the same day, after a critic and a newcomer tested the headers. Changed in round 3, after their second reports. Closed in part on 2026-12-29:
only the points directly under the owner's answer. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-29:** "Yes to all seven design questions as you recommend them", and the signature of the headers.

- When a caller hangs up before it has its answer, the server stops the work and sends nothing.
- The defaults are 1MB for the body of a request, 8192 connections, 30 seconds for every request, 10 seconds for every call to another service, and
  60 seconds for an answer to reach its reader. No limit can be switched off, and no route has a limit of its own.
- A `;` in a path is refused.

The rest of this record is the proposal. Only the points above are decided.

- **The proposal.** The server of the web starter has every limit on by default, refuses one unit over each (WEB-07), and reads HTTP/1.1 so
  strictly that no proxy in front of it can read the same bytes as another request (the half of WEB-08 that 0.1 carries). The rules are
  numbered lines at the top of `<jumper/http/http.hpp>`, so that a test and a review can name one: S1 to S7 and L1 to L7.
- **Why the rules are in the public header.** A user of the server never calls a parser. But the rules are a promise to whoever puts the
  service on a network, and the owner signs "every part that reads untrusted input in a new way" (issue #14). A promise that only the
  source holds is not signed by anyone.
- **Request smuggling: the rules S1 to S4.** Each line refuses one way in which two parsers disagree about where a request ends:
  both `content-length` and `transfer-encoding`; two `content-length` lines, also equal ones; a length that is not only digits; white space
  before the colon; a folded line; a lone LF or CR as a line end; a transfer coding other than `chunked`; a chunk size with anything after
  its digits. After every refusal the server closes the connection, so nothing after the refused request is read. Where RFC 9112 lets a
  server choose between repair and refusal, the rule is refusal.
- **Where the server refuses what an RFC says a server must accept.** Round 1 claimed that there is no such place. There are two, and
  both stay refusals that can be relaxed later:

  | The server refuses | The RFC | Why it stays |
  |---|---|---|
  | An address in full as the target: `GET http://host/path` (S1) | RFC 9112, 3.2.2: a server MUST accept it | Then the host stands in two places, and a proxy and the server can each take another one. Only a client of a forward proxy sends this form |
  | A chunk extension: `5;name=value` (S4) | RFC 9112, 7.1.1: a recipient MUST ignore an extension that it does not know | Parsers disagree on where such a line ends, which is a known way to hide a second request. No client in common use sends one |

  Round 2 also repaired the places where round 1 broke an RFC without a reason: a `transfer-encoding` whose last coding is not `chunked`
  is 400 and not 501 (RFC 9112, 6.3); `expect: 100-continue` gets `100 Continue`, which curl waits for before a large body (RFC 9110,
  10.1.1, rule S7); a first line that is too long is 414; another version is 505; one empty line before a request is skipped.
  Round 3: in an HTTP/1.0 request `expect` is ignored, as the same section demands, because an old client reads the 100 as its answer.
  The value is compared in small or capital letters.
- **Five holes that a critic found in S2, S3 and S5,** each with its shortest request: an empty `content-length`; a length that wraps
  around in 64 bits; two `host` lines in HTTP/1.0 and a `host` that is none; a `#` or a raw byte above 0x7E in the target (HAProxy read `#`
  differently from its backend: CVE-2023-45539); and a control character other than CR, LF and NUL in a header value. All are refused now.
- **The chunk lines belong to the rules too.** A size line has at most 16 digits and ends with CR LF, the lines after the last chunk
  follow S1 and S2 and count for L1, two `transfer-encoding` lines are refused, and a request with neither header has no body. A newcomer
  found each of these open in the first draft.
- **The path and the query: rules S5 and S6.** `%2F`, `%5C`, a NUL and every control character are refused, each `%XX` is decoded once,
  and a part `.` or `..` matches nothing. The first judge has these cases: Tomcat refuses `%2F` and a bad escape with 400, and a path with
  `..` is 404. A value from the path can then never carry a line end into a header of the answer.
- **A `;` in a path is refused, and here the proposal leaves Spring.** Tomcat cuts off a `;` and what follows it in each part, and the
  first judge measures 200 for `/api/v1/summary;v=1`. A proxy that guards `/admin/` lets `/admin;x/users` pass, and the server then
  serves `/admin/users`: the two read one path in two ways, which is what every rule S exists to prevent. So a `;` as it stands is 400.
  `%3B` is the letter `;` in a value. The owner agreed on 2026-12-29, although one judge case then differs.
- **A client that is gone (CTX-03).** The contract says that a client disconnect cancels the request's tasks. An ordinary close gives the
  server the same signal as a client that only ended its sending side. Round 1 followed a sentence of D-54 and did not count that signal,
  so the contract held for a reset only. The contract binds, and the sentence of D-54 was a proposal: it is corrected there. Now the end
  of what a client sends cancels the request, as Go's server does. Unlike Go, no answer is sent.
  - *The cost.* A client that closes its sending side before it has read its answer gets none. `printf ... | nc host 80` is one.
  - *A request that was sent before that end.* The server sees the end only when it has read up to it, and while a request is in flight
    it reads no further than the first byte of a next one. So of several requests that stand before the end, each is answered but the last.
    An empty line after a request is not that byte (round 3): the server reads on, so that a stray line end cannot hide that the client left.
  - *Our own client* resets its connection when a call ends early, so the called service does not depend on this rule to learn it.
- **The answer has a limit too.** Round 1 counted only a client that takes no byte for `server.idle-timeout`. One byte every 59 seconds
  then held a connection for a 1 MB answer for almost two years. `server.answer-timeout`, 60s, now runs from the first byte of an answer
  to its last.
- **A refusal must arrive.** A close with unread bytes makes the system send a reset, which can erase the 413 at the client (RFC 9112,
  9.6). So after a refusal the server closes its sending side, drops what arrives for at most 2 seconds, and then closes.
  Round 3: every answer after which the server closes is closed that way, also the answer to a request with `connection: close`.
- **The limits.**

  | Limit | Setting | Default | Over it | Spring with Tomcat |
  |---|---|---|---|---|
  | L1 header | `server.max-http-request-header-size` | 8KB | 400 | The same key and default. 400 |
  | L2 body | `server.max-request-body-size` | 1MB | 413 | No limit for a JSON body † |
  | L3 nesting | `server.max-json-nesting` | 1000 | 400 | 1000, in Jackson |
  | L4 time for the header lines, and for the body | `server.header-timeout`, `server.body-timeout` | 10s, 30s | 408 | `server.tomcat.connection-timeout`, 20s, for both, and no answer † |
  | L5 time for the application | `server.request-timeout` | 30s | 503 | None for a plain handler. `spring.mvc.async.request-timeout` for an async one, 503 † |
  | L6 idle connection, and time for an answer | `server.idle-timeout`, `server.answer-timeout` | 60s, 60s | The connection closes | `server.tomcat.keep-alive-timeout`: the documentation gives 60s, and the shipped `server.xml` 20s † |
  | L7 connections | `server.max-connections` | 8192 | The next one waits | `server.tomcat.max-connections`, 8192 |

  A key that means the same as Spring's has Spring's name (D-28). A key of our own has no `tomcat` in it. The contract also names a limit
  on streams: that belongs to HTTP/2, which is not in 0.1.
- **No limit can be switched off.** A value of 0 is refused at the start. A program that needs a large upload raises the number, and the
  number is then in its settings for everyone to see.
- **L5 and plain code.** Nothing can interrupt plain code (D-53). The limit cancels the work of the request. Round 1 then threw the
  answer away: a handler that placed an order at 30.1s returned 201, the server sent 503, and a client that repeats after a 503 placed the
  order twice. The signed `with_timeout` gives a result that comes in spite of the limit to its caller. So an answer that the application
  still gives is sent, and the 503 is for work that ended without one. A middleware that waits after such an answer is cancelled there,
  so a transaction around a late handler rolls back and the client gets 503: the two agree. The server logs a warning with the route.
- **Where L3 and L5 stand.** L3 is found when the library reads a body for a handler, after the middleware. L5 answers when the work has
  ended. Neither is "before any code of the application runs", and the header no longer says so.
- **Half a request is not in flight.** A connection that has sent only `G` could hold the stop until its last second. The stop closes it.
- **The stop.** The server may use what is left of `jumper.stop.timeout` but half a second. When requests run that long, the stop functions
  after it share that half second (D-43 gives all of them one time together).
  - *Round 3: an answer that is being written.* The text covered a connection that waits, half a request, and a request that still
    runs. An answer on its way out is none of these. One client that reads slowly held the stop function for up to `server.answer-timeout`,
    60s, against the 8s of the stop, and by D-43 every later stop function was then not called. Now the server closes every connection
    that is left half a second before its time is over, also one whose answer is not written to its end. A request that the stop cancels is answered
    as L5 says.
  - *For the builder:* a test with one client that sends slowly and one that reads slowly, both across a stop.
- **Forwarded headers (WEB-10).** `server.trusted-proxies` is empty by default, so `x-forwarded-for` and `x-forwarded-proto` change nothing.
  With a list, they count only when the other end of the connection is in it, and the client address is the last one that is not in the
  list: an address that a client wrote itself stands left of it and is never taken. `Request::client_address()` and `Request::scheme()` are
  the two readings that a test compares. The `forwarded` header of RFC 7239 is not read: one header with one rule is easier to keep right.
- **The lines that the owner signs** (D-09): S1 to S7, L1 to L7, the paragraph "A client that is gone", the paragraph on `server.trusted-proxies`, and the sentence "No limit can
  be switched off".
- **When the port opens.** In the phase `serving`, after the start functions of the earlier phases. D-43 and D-47 left "a probe port that
  opens before the startup tasks" to this job. The proposal: no second port in these four modules. A probe belongs to jumper-ops,
  which adds a second `jumper::HttpServer` under a tag, in an earlier phase, with its own prefix of settings. Nothing here blocks that: the
  server is a component like any other, and the router takes route sets by a tag then.
- **What the first judge may show.** Its case with a header of 20000 bytes expects 400, which L1 gives. The exact limits are "not judged"
  there, so these numbers are ours to choose.
- **The cost if we are wrong.** A limit that is too low fails a real client with a clear status, and one setting repairs it. A rule S that is
  too strict refuses a real client with 400: chunk extensions and a lone LF are the two that old clients send. Both can be relaxed later
  without breaking anyone. The other direction cannot be taken back.
- **What would reopen it.** A smuggling corpus (the builder of jumper-http chooses one) that finds a disagreement that no rule covers. A client of the thin
  slice that a rule refuses.
- **Decided: a caller that hangs up ends its request.** CTX-03 asks us to stop the work, and Go stops it too. Go still sends an answer that is
  ready, and we send none. We can add that later. A caller that only says "I have sent everything" looks the same to us. *The cost if we are
  wrong:* a script that sends its request and closes its sending side at once, such as `nc`, gets no answer.
- **Decided: the defaults above.** *The cost if we are wrong:* a ported service refuses large posts with 413 until one setting is raised. A ported
  report that needs 45 seconds gets 503 until the limit is raised for all routes. A large download over a slow line is cut off until the limit is
  raised. The other side of it: each connection may hold one body before any login runs, so strangers can fill 8 GB by default.
  Since D-87 all bodies together have a limit, `server.max-total-request-body-size`, 8MB.
- **Decided with D-66, section 4:** the refusal of `;` in a path.
- **Decided here as a proposal, with no question.** The probe port waits for jumper-ops. A forwarded address may carry a port. A line break in a query is refused: a form with a text area that is sent with
  GET fails, and the map has the row.
- **Rows for the map:** the rows of the table above with †, `server.forward-headers-strategy`, `server.shutdown=graceful`, `%2F` and `;` in a path.
- **Where it shows:** `libs/http/include/jumper/http/http.hpp` (the top, `HttpServer`, `Request::client_address`, `Request::scheme`),
  `libs/json/include/jumper/json/json.hpp` (`JsonLimits`).
