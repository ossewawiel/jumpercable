# D-63. What are a request and a response, and how does a service call another one?

Proposed 2026-12-28 by the designer of issue #14, stage 2. Changed in round 2 the same day, after a critic and a newcomer tested the headers. Changed in round 3, after their second reports. Closed in part on 2026-12-29:
only the points directly under the owner's answer. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-29:** "Yes to all seven design questions as you recommend them", and the signature of the headers.

- The client returns every status as an answer, also a 404 or a 500, and throws nothing for it.

The rest of this record is the proposal. Only the points above are decided.

- **The proposal.** One `jumper::Request` and one `jumper::Response` for both directions. A handler receives a request and returns a response,
  and a client sends a request and receives a response. Both are values that never change: `with_header` gives a new one. A copy is one
  shared pointer, so an awaiting function takes them by value, as D-48 demands.
- **Why one pair.** A reader learns four functions once. A proxy passes an answer on without a conversion (sketch 9). A test builds the
  request that it sends with the type that its handler reads.
- **Two clients, as D-30 gives two call styles.** `jumper::HttpClient` waits on its thread. `jumper::AwaitingHttpClient` has the same
  functions, and each gives a task. A plain function that returned a task would be awaited by mistake, and one class with both would need
  two names for each call. On an event loop the plain client throws JUMPER-ASYNC-0001, as every plain wait does there.
- **A status is a value.** `http.get(url)` returns the answer for a 404 and for a 500. The caller decides: `examples/call-another-service.cpp`
  turns a 404 into an empty optional. Spring's `RestClient` throws for 4xx and 5xx unless a handler is set. Java's own `HttpClient` returns
  the answer. An exception for a 404 is the throw that D-06 keeps for what the caller does not expect.
- **CTX-05: the trace and the time that remains.** The client runs under the context of the request that calls it.
  - It sends the trace as `traceparent`. jumper-telemetry owns the format and the choice of a new span id (D-51).
  - The call ends when the caller's time ends, because every wait under a limit ends then (D-51): with `jumper::Cancelled`. A call for work
    that has no time left sends nothing. So "the deadline passes to the call as the time that remains" holds without a header on the wire.
  - The client's own limit, `jumper.http.client.timeout`, ends a call with `jumper::DeadlineExceeded`. A nearer limit for one call is
    `jumper::with_timeout`, in awaiting code.
  - No header tells the other service how much time is left. There is no standard for it (gRPC has `grpc-timeout`). It is in D-66.
- **Round 2: the client had no rules for what it reads.** The header said that the client reads what a stranger sends, and gave rules
  for requests only. Now an answer is read by the server's rules S2, S3 and S4, an answer cut short ends the call, an answer below 200 is
  skipped, and the header lines have a limit, `jumper.http.client.max-response-header-size`.
- **Round 3: the client's rules, held against RFC 9112, 6.3, line by line.** That section says where a message ends. A critic found
  that a 204 fell through the rules of round 2: our own server sends it without `content-length` and keeps the connection, so the
  client waited for a close and gave up after 10s. Four sentences are new in the header, marked below.

  | RFC 9112, 6.3 | The client | Where in `http.hpp` |
  |---|---|---|
  | 1. An answer to HEAD, and a 1xx, 204 or 304, ends at the first empty line, whatever its header lines say | The same. A 1xx is skipped, and the next answer is read. The header lines must still pass S2 and S3 | "An answer to HEAD ... has no body" (**new**), "below 200 is skipped" |
  | 2. A 2xx answer to CONNECT turns the connection into a tunnel | No CONNECT is sent: `jumper::Request` refuses that method | The constructor of `Request` (**new**) |
  | 3. Both length headers: `transfer-encoding` wins, and it "ought to be handled as an error" | An error: JUMPER-HTTP-0001 | S3 |
  | 4. `chunked` as the last coding: the chunks say where the body ends. In an answer with another last coding: read to the close | Chunks by S4. Another last coding, and any coding before `chunked`, is an error, because the client decodes none. **Stricter than the RFC** | S3, S4 |
  | 5. A `content-length` that is no number cannot be repaired. A list of equal numbers may be read as one | An error for both. Two lines and `5, 5` are refused: RFC 9110, 8.6 lets a recipient do so | S3 |
  | 6. A valid `content-length`: that many bytes. A close before the last of them: the message is incomplete | The same: JUMPER-HTTP-0001 | "ends before its length" |
  | 7. A request with neither header has no body | Not about an answer | |
  | 8. An answer with neither header ends with its connection | The same, up to `max-response-size` and the limit of the call | "Any other answer with neither length header" |
  | After the list: a request with a body carries a valid length or chunks, and chunks only for a server that is known to speak 1.1 | Always `content-length`, never chunks | "A body goes with its `content-length`" (**new**) |
  | After the list: bytes after the last answer are never a second answer | The connection closes after the answer, and what is left is dropped | "closes that connection after the answer" |
  | 9.3, which 6.3 leans on: a client that uses a connection once MUST send `connection: close` | It does | "with `connection: close`" (**new**) |
  | 7.1.1: a recipient MUST ignore a chunk extension that it does not know | The client refuses it, as the server does (S4): one reader for both directions. **A departure**, with the reason that D-64 gives for the server. *The cost:* a service that sends chunk extensions cannot be called. None in common use does | S4 |
  | 5.2 of the RFC: a user agent MUST replace a folded header line with spaces | The client refuses it, as the server does (S2). **A departure** too, and as easy to relax later | S2 |

  The client's list now also names the line ends of S1 and the form of the first line, so two builders refuse the same lone LF.
- **One connection for each call in 0.1.** With reuse, one badly framed answer shifts every later one, so one caller gets the data of
  another. And "never repeated" fails a call when an idle connection closes at the wrong moment. A connection for each call has neither
  problem, and costs one handshake, which is cheap without TLS. A pool is an addition (D-66).
  - *The other cost is ports.* Each call takes a local port. The side that closes first keeps its port for a time after the close:
    about 60s on Linux †. Linux gives 28,232 local ports by default (32768 to 60999), and takes a waiting one again only for the local
    address †. When the client is the side that closes first, that is 28,232 / 60, about 470 calls a second to one address, before a
    call fails at `connect`. Our own server closes first after a request with `connection: close`, so the wait is then on its side.
    † From memory of the kernel's documentation, as a critic gave it. Not measured here: the builder of the client measures it.
- **A call that ends early resets its connection.** The called service then sees a client that is gone at once, and cancels (CTX-03, D-64).
- **`jumper::url_encoded` cannot stop `..`.** `.` is a letter that stays, and `%2E%2E` equals `..` (RFC 3986, 6.2.2.2). Round 1 said that
  the function stops it. Now `jumper::Request` refuses an address with a part `.` or `..`, in both spellings, and an `@` before the path.
- **The default limit is 10s, not 30s.** The limit of a request is 30s and starts first. With 30s for the client too, a hung neighbour
  always ended as a cancellation and a 503, and the 504 of D-60 never happened. *The cost if wrong:* a called service that needs 20s fails
  until one setting is raised.
- **A dropped answer warns.** `Request`, `Response` and the calls `send` and `get` are `[[nodiscard]]`. `examples/wrong/client_answer_unread.cpp`
  and `response_header_dropped.cpp` are refused by all four compilers. One case stays silent on GCC 14 and GCC 15: the answer of
  `co_await http.get(...)`, because GCC gives no warning for the dropped result of a `co_await`. Clang and MSVC warn. The warning for it
  belongs on the awaiter of `jumper::Task`, which is a signed header (`trials/web-routes/README.md`, section 4).
- **It sends each request once.** No retry is hidden in the client, so a POST never arrives twice. Retries belong to a decorator that the
  caller chooses (`trials/decorators`).
- **The lines that decide the safety of the client** (the owner signs them, D-09), in `http.hpp`:
  1. `Request::with_header`: a name that is no token, and a value with a control character other than a tab, throw. A value from a user can then never add a line
     or a second request. The four headers that frame a message are written by the library only.
  2. "The client": the fault of a failed call names the host and the port, and never the path, the query or a header.
  3. `jumper.http.client.max-response-size`, 10MB: an answer larger than that ends the call. The other end is a stranger too.
  4. It follows no redirect, so an answer cannot send a request with its headers to another host.
  5. `jumper::url_encoded`: the one way to put a value into an address. A newcomer wrote `url + sku` from the first example of the header,
     with a `sku` from the path of its own request: `..%2F` and `?` in it reach another path of the called service. The example now
     encodes, and the constructor of `Request` refuses an address with a space, a control character or a `#`.
- **Where the plain client may not be called.** On an event loop, and inside `jumper::blocking`: both are the rule of D-53 for a plain wait
  for an event loop. A plain handler and a test call it freely.
- **TST-01 needs no test type.** The test starts the application with `server.port` 0, asks `jumper::HttpServer` for its `url()`, and calls it
  with the `jumper::HttpClient` of the client starter: eight lines in `examples/test-a-route.cpp`. The requests go through the real parser.
- **0.1 has no TLS**, so the client refuses `https://` with a code that says so. A call to a public service goes through a proxy of the
  platform until then. This is the largest gap of the client, and D-66 lists it.
- **The cost if we are wrong.** A base address and default headers for one service are a small class around the client, or an addition
  (`with_base`). A typed client, as Spring's HTTP interfaces, is tier 3 in the map and builds on these two classes.
- **What would reopen it.** The thin slice calling a service that only speaks HTTPS. A body that must be sent or read in parts.
- **Decided: every status is an answer, against `RestClient`.** *The cost if we are wrong:* a ported service that relied on the exception for a
  500 goes on with a failed answer when it does not read the status. A dropped answer is a compiler warning, on GCC not for an awaited
  call. An answer that is kept and never asked for its status is silent.
- **Decided here as a proposal, with no question.**
  1. *Is a client without TLS acceptable for 0.1?* *Recommended:* yes, with the refusal. *The cost if wrong:* the thin slice cannot call
     a real outside service, and TLS brings a dependency on a TLS library into the build of jumper-net.
- **Rows for the map:** `RestClient`, `RestTemplate`, `WebClient`, the status handler, `ClientHttpRequestInterceptor`, redirects.
- **Where it shows:** `libs/http/include/jumper/http/http.hpp` (`Request`, `Response`, `HttpClient`, `AwaitingHttpClient`),
  `examples/call-another-service.cpp`, `examples/test-a-route.cpp`, `examples/sketches/web.cpp` sketch 9.
