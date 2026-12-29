# D-65. Does jumper-net have a public header in 0.1?

Proposed 2026-12-28 by the designer of issue #14, stage 2. Not closed: only the owner closes a decision.

- **The proposal.** No. jumper-net has no public header and no public name in 0.1. It is a library that jumper-http links, with headers
  under its own `src/`. There is no `libs/net` folder until a job builds it.
- **Why.** A public header is for someone outside the library. In 0.1 nobody outside writes a server or a client of another protocol:
  jumper-http is the only user of a socket, and jumper-sql wraps drivers that bring their own (D-16). No example and no contract needs a
  socket type. A public socket would be signed by the owner as untrusted input in a new way, and then kept stable, for no user.
- **The settings are not its own either.** `server.port`, `server.address` and the limits are settings of the server, and they stand in
  `<jumper/http/http.hpp>` (D-64). jumper-net reads no setting.
- **What binds its builder instead.** D-54, "What stage 2 must take from this", is the contract of its waits. In short:
  - A wait either takes nothing from the socket (`readable()`, `closed()`, ready to accept) or is safe to cancel (`read()`, `write()`,
    `accept()`): a cancelled `read()` has taken no byte that a later `read()` will miss.
  - `readable()` ends whenever `read()` would not wait: new bytes, bytes that are already there, and the end of the connection.
  - `read()` gives "closed" as a value. `closed()` ends only when the connection is of no use: a client that only stopped sending still
    gets its answer, as `http.hpp` promises.
  - Every wait ends with `jumper::Cancelled` at once when its work is asked to end.
  - Its waits derive from `jumper::detail::own_wait` of jumper-async, and its functions return `jumper::Task`. Using a `detail` name of
    another module is what jumper-config and jumper-container already do with jumper-base. It stays inside the library.
- **What jumper-http does with it** is in D-54 too: one task for each connection in one `jumper::TaskScope` of the server, the request in a
  `jumper::first` against `closed()`, and a `catch` in the task of each request.
- **Asio stays an implementation detail** (D-16, TL-25). Its types appear in no header that a user can include.
- **The cost if we are wrong.** Someone who wants to serve another protocol on our event loops cannot in 0.1. Adding a public header later
  is an addition: by then two users inside the library (HTTP/1.1, and HTTP/2 after 0.1) have shaped it, which is the usual condition for a
  good interface.
- **What would reopen it.** A second protocol in the plan: web sockets, a message broker without a driver of its own, or gRPC.
- **Decided here as a proposal, with no question.**
  1. *Is a jumper-net without a public header acceptable for 0.1?* *Recommended:* yes. *The cost if wrong:* the architecture table of the
     spec lists it as a module, and a reader looks for its header. The table gets a note.
- **Rows for the map:** none. Spring has no public socket layer of its own either: it uses Netty or a servlet container.
- **Where it shows:** nowhere in `libs/`. D-54 and this record are what the builder reads.
