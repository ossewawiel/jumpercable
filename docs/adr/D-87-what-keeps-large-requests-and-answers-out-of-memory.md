# D-87. What keeps large requests and answers out of memory?

Proposed 2027-01-02 by the designer of issue #26, which also designs the limit that issue #24 asks for.
Closed 2027-01-02.

**The owner's answer, 2027-01-02:** "Yes merge it", to the question whether the owner signs all four parts of the header changes, with the new contract WEB-12, so that
pull request #28 can merge. Each part had a recommendation, its price, what speaks against it and the exact words.

- The four limits are as recommended, and WEB-12 is a contract, in the words of section 8.
- The gaps of section 6 stay open. Issue #24 stays open until the case of many small bodies with full lists is measured.
- What is not built comes back to the owner when the build or the second measurement shows that it is wrong.

Where the text below says "proposal" or "recommended", that is what the owner decided. A claim with † is still from memory: check it before
somebody builds on it.

The figures are in `docs/releases/0.1/thin-slice.md`, cited here as TS with the name of the part. These are rows 15, 23 and 28 of section 2
there, and the first two points of section 9, "What stays open".

WEB-07 says that the limits are on by default. Each limit of today counts one thing of one request. Four places have no limit, and each
can take the memory of a small container:

| What | What it took | Where |
|---|---|---|
| Many bodies at the same moment. One body may have 1MB, and 8,192 connections may each hold one | 15 names of 1 MB took the process to 99 MiB. 25 of them ended it in 128 MiB, in 3 of 3 runs. 200 names of 100 kB ended it in 4 of 4 | TS, section 9 |
| A long list in one body. A `{}` is three bytes, and it becomes a whole struct | 40 bodies of 1 MB took a service to 336 MB | TS, row 28 |
| The answer to one statement. The driver reads it whole | With a fixed limit of 64 MB in the slice, an answer of 500 MB took the process to 131 MB | TS, row 15 |
| The spans that wait for their batch. The queue counts spans, and a span may hold 128 texts of 1024 bytes | 2,048 spans can take 256 MB. A calculation | TS, row 23 |

## 1. The four limits

| | Setting | Default | One over | Counted where |
|---|---|---|---|---|
| L8, new | `server.max-total-request-body-size` | 8MB | 503 with `retry-after: 1` for a body that does not fit | All bodies that the server holds at one moment, in bytes as they arrive |
| L3, a second number | `server.max-json-list-items` | 10000 | 400 | The items of all lists in one body. `JsonLimits::list_items` for a caller of `from_json` |
| New | `jumper.datasource.max-answer-size` | 10MB | The call throws JUMPER-SQL-0018, and the connection is dropped | The answer to one statement, in bytes, as the driver counts it |
| No setting | | 8MB | The span is dropped and counted, as `queue_full` | The texts of the attributes of all spans that wait |

None can be switched off, as the owner decided for every limit of the server (D-64). Each can be made larger.

## 2. All bodies together (issue #24)

- **The name.** `server.max-total-request-body-size`. It sits beside `server.max-request-body-size`, and the word `total` is the difference.
  `server.max-request-bodies-size` was the other candidate: one letter from the name of the limit for one body, so a typing mistake sets the
  wrong one, and both are valid.
- **What counts.** The bytes of each body, after the chunks are joined, as they arrive. A chunk counts by the bytes that it carries, and not by
  its size line. The first form of this record counted a body with a `content-length` whole, from its header lines on. Then eight connections
  that sent header lines and nothing more held the whole limit for 30 seconds, for the price of a few hundred bytes. Now a caller must send
  what he holds.
- **The early answer stays.** A body whose `content-length` is larger than what is left at that moment is refused before the server reads it,
  and gets no `100 Continue`. L2 is looked at first, so a body over both limits gets 413.
- **Until when.** Until the work of the request has ended and the server has let go of the body. The first form said "until the request is
  answered or its connection closes". That was too early when a client hung up while a plain handler still held the body, and too late while
  a client read the answer slowly.
- **A body that is refused, or that breaks off,** stops counting at that moment. What the server then drops does not count.
- **The items of a list do not count for L8.** L8 counts bytes of bodies and nothing else. Section 6, point 1, has the hole that this leaves,
  and the option that is not proposed.
- **A request that waits in the queue of the plain pool holds its body,** and the body counts. 8MB over the 1,000 places of D-85 is about 8 kB
  each. So with larger bodies L8 is full before the queue is.
- **What the client gets: 503, with `retry-after: 1`.** The request is sound, and the same request fits a moment later. 413 would say that the
  body is too large, and a client does not send such a request again. 429 is about one caller. The 503 of `server.request-timeout` looks the
  same and means another thing: its work may have been done, so it has no `retry-after`. The header is how a client tells the two apart.
  **The number 1 is a choice. Nobody measured how long the server stays full.** A full plain pool answers 503 too (`web.hpp`), without the
  header: that answer is not part of this record. The server closes the connection as after every refusal.
- **What the log says.** One warning when the refusing begins, and then at most one every 10 seconds, each with the count since the line before:
  `JUMPER-HTTP-0005`, with `limit`, `held` and `refused`. A line for each refused request would let a stranger fill the log.
- **The default, 8MB.** Section 6 has the sum. The options:

| | The default | Its price |
|---|---|---|
| **A, recommended** | 8MB, the same on every machine | A large server takes 8 bodies of 1 MB at one moment, and answers 503 to the ninth, with memory to spare. Its operator sets one line, and the log line names the setting |
| B | A part of the memory that the program may use, such as one sixteenth, and at least 8MB | A test passes on a large machine and the same program refuses in a small container. "The memory that the program may use" is rule CN-09 of `docs/research/04-cloud-footprint.md`, which is planned for gate G2 and not built |
| C | 64MB | 64 bodies of 1 MB end a container of 128 MiB, as today |

- **What the limit does not do.** It counts bodies, and not the copies. And one caller can still fill it. He sends 8 MB in bodies, and holds
  back the last byte of each. The limit is then full for `server.body-timeout`, 30 seconds. In that time every other body is refused, also
  one that was let in and is half read: several honest uploads that began together can lose to each other. Requests without a body go on.
  So the attack now costs 8 MB of traffic for each 30 seconds, and no longer a few header lines. The limit turns the end of the process into
  refusals. A limit for each caller belongs to a proxy, or to a later record.
- **A value smaller than `server.max-request-body-size`** is refused at the start: no body of the allowed size could ever fit. With that rule a
  body of the size that L2 allows always fits in a server that holds no other body.

## 3. The items of lists (row 28)

- **What counts.** The items of all lists of one text, together. `[[1,2],[3]]` has five. The members of an object do not count: a struct has a
  fixed number of fields, and a member that no field has is checked and not kept.
- **Why a count of items, and not of all values.** The row proposed `JsonLimits::values`. A count of every value also counts the members of
  each object, so one order with ten fields counts ten times. The memory that a stranger can force is the number of items times the size of
  an item. So the name says items: `JsonLimits::list_items` and `server.max-json-list-items`.
- **A list that no field has counts too.** The limit is then one of the text alone, and a test needs no struct to say what is refused.
- **`Json::parse` counts members too.** `from_json` keeps a member only when a field has it. `jumper::Json::parse` keeps every member of an
  object, so there a member costs what an item costs, and counts as one.
- **The limit also holds for what a program reads from another service.** `jumper::HttpClient` takes an answer of 10MB. `from_json` refuses a
  list of more than 10,000 items in it, until the caller passes a `JsonLimits` with a larger number. That is the price of one default for
  every text: a program that reads long lists from a service that it trusts writes one more argument.
- **The default, 10000.** A body of 1MB holds about 34,000 items of real data at 30 bytes each, and about 350,000 of `{}`. So 10,000 stops the
  attack at a thirtieth, and lets a list of 10,000 orders pass. An import with more sets the number.

| | The default | Its price |
|---|---|---|
| A | 1000 | A bulk request with 2,000 rows gets 400 until somebody sets the number |
| **B, recommended** | 10000 | Ten times the memory of A in the worst case: section 6 |
| C | No default limit, and only the field | Row 28 stays as it is for every service that does not know of the field |

- **What the client gets: 400,** as for nesting. The fault has JUMPER-JSON-0007 and the detail `limit`.
- **Spring** has no such limit †. Jackson limits nesting to 1000, which is where our 1000 comes from, and it does not limit the number of
  items by default †.

## 4. The answer to a statement (row 15)

- **The setting.** `jumper.datasource.max-answer-size`, 10MB, and at least 1KB. 10MB is the limit of an answer from another service too
  (`jumper.http.client.max-response-size`), so "an answer from outside has 10MB" is one number to remember.
- **How the driver learns it.** `SqlAddress` gets a last field, `max_answer_size`. The pool fills it, and `open` hands it to each session. A
  field at the end, with a default of 0 that means "no limit", follows the rule by which `driver.hpp` grows. A driver of today that does not
  read it still builds.
- **What the caller gets.** A jumper::Error with a code of its own, JUMPER-SQL-0018. The slice reports its fixed limit as
  `statement_refused`, "the database does not take the statement", which is not what happened. `answered` is `no`: an `insert` with
  `returning` may have run.
- **The connection is dropped.** The rest of the answer is still on it.
- **One row has no limit.** PostgreSQL's client library hands a row over whole, and one value can have 1 GB
  (<https://www.postgresql.org/docs/17/limits.html>, read on 2027-01-02). The header of the driver says so, and says what to do.
- **What the driver counts, and what 10MB then is.** The bytes of each value, 24 bytes for each row, and 64 bytes for each column of each row,
  a null too. That is what the slice counts, and what a row takes in memory: its list, and one value of 64 bytes for each column
  (`libs/postgres/src/driver.cpp`, `take_rows`). The first form of this record left the columns out. Then a row of 100 null columns counted 24
  bytes and held about 6,400. With the columns, in ordinary rows:

  | A row | It counts | 10MB holds |
  |---|---|---|
  | 3 columns, 40 bytes of values | 256 bytes | about 41,000 rows |
  | 10 columns, 200 bytes of values | 864 bytes | about 12,000 rows |
  | 30 columns, 1,000 bytes of values | 2,944 bytes | about 3,600 rows |
  | 100 columns, all null | 6,424 bytes | about 1,600 rows |

  So more than half of the count of an ordinary row is the columns, and not the data. A list of 20,000 orders in one statement fails with the
  default. The 64 is the size of a value in the build of the slice on Linux. The header promises the number, so the driver must use 64 and
  not the size that a compiler gives.
- **The limit is for each statement.** A pool of 10 can hold ten such answers at one moment. While the list of rows grows, the process can hold
  three times the answer for a moment (TS, row 15). So the default does not protect a container of 128 MiB from ten large answers at once.
  A limit for all answers together is not proposed: no run asked for it, and a statement is the program's own, with a `limit` that the
  program can write.

| | The default | Its price |
|---|---|---|
| **A, recommended** | 10MB | A report that reads 50 MB in one statement fails until the setting is raised |
| B | 64MB, as the slice | 131 MB for one statement, measured |
| C | 1MB | Many honest lists of rows with text are larger |

## 5. The spans that wait (row 23)

The row proposed one sentence, and the slice does exactly that: at most 8 MB of texts, and what is over is dropped as `queue_full`. No setting.
`otel.bsp.max.queue.size` is OpenTelemetry's name, and it counts spans. A second setting of our own beside it is not needed: the count of spans is
still the handle, and 8MB holds 2,048 spans with 4 kB of texts each.

## 6. How the numbers add up in 128 MiB

The check of issue #24: in a container of 128 MiB the service survives 25, 40 and 60 names of 1 MB, 200 names of 100 kB, and a list of `{}`
in 40 bodies of 1 MB, each sent at once, and answers the next request.

What a body costs inside the process: the body stays, the field is a copy, and the client, the pool and the driver of `jumper-sql` copy the
value again (TS, section 9). Measured: 15 names of 1 MB took 99 MiB, and the service has about 19 MiB after a load without them (TS, "Where the
memory goes"). So 1 MB of body costs about 5.3 MiB at its peak.

| The load | What the limits let in | The sum |
|---|---|---|
| 25, 40 or 60 names of 1 MB | 8 MB of bodies. Every body may begin. A body whose next bytes do not fit gets 503, and gives back what it held | 19 + 8 x 5.3 = about 62 MiB |
| 200 names of 100 kB | 80 bodies, 8 MB | The same, about 62 MiB |
| A list of `{}` in 40 bodies of 1 MB | 8 bodies. Each reader stops at item 10,001 | 19 + 8 for the bodies + 8 x 10,000 x (20 + the size of an item). With an item of 100 bytes: about 37 MiB |

So each load of the check fits, with room to spare. These sums are calculations from measurements of single loads, and they were made before
anything had the limits.

**Measured on 2027-01-02 with the limits built,** by `bench/limits/check.py`, in a container of 128 MiB with 1 CPU, on a PC that did other
work too: three runs of each load without the limits, and four with them. The base had 200 plain threads and 100 places, and not the pool of D-85. The memory is the most that the process
itself held (`VmHWM`).

| The load | At 3933883, without the limits | With the limits | What fitted |
|---|---|---|---|
| 25 names of 1 MB | Ended, 3 of 3 | Lives, 50 to 60 MiB | 8 of 25 |
| 40 names of 1 MB | Ended, 3 of 3 | Lives, 43 to 57 MiB | 8 of 40 |
| 60 names of 1 MB | Ended, 3 of 3 | Lives, 55 to 64 MiB | 8 of 60 |
| 200 names of 100 kB | Lived, 3 of 3, at 124 to 129 MiB. The log of the slice has 4 of 4 ended | Lives, 62 to 66 MiB | 92 to 111 of 200 |
| A list of `{}` in 40 bodies of 1 MB, a plain handler | Ended, 3 of 3 | Lives, 19 to 21 MiB | 8 or 9 of 40, and each got 400 |
| The same, an awaiting handler | Ended, 3 of 3 | Lives, 19 to 21 MiB | 8 of 40, and each got 400 |

Each body that did not fit got 503 with `retry-after: 1`, and the service answered the next request.

What does not add up, and the owner should know it:

1. **Many small bodies, each with a full list. This hole stays open.** 10,000 `{}` are 30 kB, and the reader builds 10,000 items from them: 40
   bytes for each byte of the body, with an item of 100 bytes. The limit of items bounds one body, and not all of them. L8 counts the 30 kB.

   | The handler | How many bodies are read at one moment | The sum with an item of 100 bytes. Calculated |
   |---|---|---|
   | Plain, 1 CPU | 20, one for each thread | 24 MB |
   | Plain, 4 CPUs | 80 | about 96 MB |
   | Plain, 10 CPUs and more | 200 | about 240 MB |
   | Awaiting, on a route without a login | About 280, which is 8 MB of such bodies | about 335 MB |

   So 8 MB of traffic can end a service of 128 MiB that has an awaiting handler with a list on an open route. The check of #24 does not have
   this load.

   **Measured on 2027-01-02, and the service ends.** The same container, with bodies of 10,000 `{}` (30 kB), an item of 104 bytes, and a handler
   that keeps its list for 500 ms (`bench/limits/check.py --many`, three runs of each):

   | The handler | Bodies at once | What happened |
   |---|---|---|
   | Plain, 200 threads and 100 places, the default of the base | 400 | **Ended, 3 of 3** |
   | Plain, 20 threads and 1,000 places, set by hand as D-85 has them for 1 CPU | 400 | Lives, 75 MiB. 279 were read, and 121 got 503 |
   | Awaiting | 100 | Lives, 109 to 110 MiB, for 3 MB of bodies. None was refused |
   | Awaiting | 400 | **Ended, 3 of 3** |

   So the limits of this record do not close the hole for an awaiting handler, and for a plain one only a small pool does. With 20 threads
   the process held more than the table above says: 75 MiB, against 24 MB for the lists and about 19 MiB for the service. 8 MB of bodies
   are in it. Where the rest goes was not measured. The repair is the owner's to decide.

   **An option, which was not proposed before the two were measured:** each item of a list that the library
   reads for a handler counts a fixed number of bytes for L8, such as 64. Such a body then counts 30 kB and 640 kB, 8 MB hold 12 of them, and
   the sum is about 14 MB for every kind of handler. Its price: an honest body with 10,000 numbers counts 640 kB beyond its bytes. L8 then
   counts more than bodies, so a body of the size that L2 allows no longer always fits. And the refusal can come after the middleware ran,
   which no other refusal of the server does. The first form of this repair had it in `http.hpp`. It is out again: nobody built it, and
   nobody measured it.
2. **A large item.** The sums grow with the size of the struct in the list. An item of 1 kB takes ten times the figures above. A count of the
   real size needs that size in the tables of a field list, which `describe.hpp` does not hold. Not proposed.
3. **Ten large answers at once:** section 4.
4. **A batch of spans on its way.** The 8 MB of section 5 are for the spans that wait. A batch that was taken from the queue is held until it
   is sent, and once more in the form that goes over the wire. So telemetry can hold the waiting 8 MB, a batch of up to 8 MB and its copy:
   about 24 MB at the worst moment. A calculation: the exporter takes a batch out of the queue and then writes it into its wire form
   (`libs/telemetry/src/exporter.cpp`). Nobody measured it.
5. **All at once.** Each limit stands for itself. The worst of each at the same moment does not fit 128 MiB, and nobody measured a mix.

A bound that holds for every mix counts what the process really holds, and refuses before the container ends it. That is rule CN-09, at gate
G2. This record does not build it. It makes the four known ways to end a small service refusals, and says which remain.


## 7. The exact words

| # | Header | The words now | The exact words | The reason | The price |
|---|---|---|---|---|---|
| 1 | `http.hpp`, a new limit after L7 | | "L8. `server.max-total-request-body-size`, 8MB: the bodies of all requests that the server holds at one moment, together, in bytes after the chunks are joined. A body counts byte by byte as it arrives, with a `content-length` or in chunks. A chunk counts by the bytes that it carries, and not by its size line. A body counts until the work of the request has ended and the server has let go of the body. So it still counts after the client hung up, while a plain handler runs on, and it no longer counts while a client reads the answer. A body that is refused, or that breaks off, stops counting at that moment, and what the server then drops does not count. What does not fit in what is left: 503, with `retry-after: 1`. The server answers before it reads a body whose `content-length` is larger than what is left at that moment. L2 is looked at first, so a body over both limits gets 413. The request is sound and the server is full, so a client may send it again. The 503 of L5 has no `retry-after`: its work may have been done. A request without a body always fits. The server logs a warning with JUMPER-HTTP-0005 when it begins to refuse, and then at most one every 10 seconds. A value smaller than L2 is refused at the start. So a body of the size that L2 allows always fits in a server that holds no other body. What the limit does not do: a caller who sends 8MB, and holds back the last byte of each body, keeps the limit full for `server.body-timeout`. In that time every other body is refused, also one that was let in and is half read. And the limit counts the bodies, and not the copies that a program makes of them: a text that goes from a body into a field and on to a database is held several times while its handler runs." | Issue #24, section 2 | Honest requests get 503 while the server is full. One caller can fill it for 8 MB of traffic |
| 2 | `http.hpp`, L7, the last sentence | "Each connection may hold one body of L2 before any login runs: 8 GB by default." | "Each connection may hold one body of L2 before any login runs, and L8 limits those bodies together." | With L8 the 8 GB are no longer true | None |
| 3 | `http.hpp`, L3 | "`server.max-json-nesting`, 1000: for a body that the library reads for a handler, when it reads it, which is after the middleware. One more: 400. A handler that calls `jumper::from_json` itself passes its own `jumper::JsonLimits`, which is 1000 too unless it says otherwise." | "`server.max-json-nesting`, 1000, and `server.max-json-list-items`, 10000: for a body that the library reads for a handler, when it reads it, which is after the middleware. One more of either: 400. A handler that calls `jumper::from_json` itself passes its own `jumper::JsonLimits`, which has the same two numbers unless it says otherwise." | Row 28 | A body with more than 10,000 items gets 400 until the number is set |
| 4 | `http.hpp`, the sentence before S1, and the codes | "the limits L1, L2 and L4 refuse" | "the limits L1, L2, L4 and L8 refuse". And a code: "`bodies_over_limit{"JUMPER-HTTP-0005"}`: The bodies of the requests together are over `server.max-total-request-body-size`, and the server answers 503 to a body that does not fit. It is a warning in the log, and no call throws it. Details: `limit`, `held` (the bytes of the bodies that the server held at that moment) and `refused` (the requests that it refused since the line before)." | What the log says | None |
| 5 | `json.hpp`, `JsonLimits`, rule 2 and the codes | "A value may sit inside `JsonLimits::nesting` lists and objects, and one more is refused." | The rule: "A value may sit inside `JsonLimits::nesting` lists and objects, and one more is refused. The lists of one text may hold `JsonLimits::list_items` items together, and one more is refused. `Json::parse` counts each member of an object as an item too, because it keeps every member." The field: "`std::size_t list_items = 10000;` How many items the lists of one text may hold together. `[[1,2],[3]]` has five: two lists and three numbers. One more than this is refused, when the reader comes to it. A list that no field has counts too: the limit is one of the text, and not of the struct. The members of an object do not count in `from_json`: a struct has a fixed number of fields, and a member that no field has is not kept. `Json::parse` keeps every member, so there each member counts as an item." With three sentences on why it is there, and one on its price: "It holds for every text that is read, also for the answer of another service: `jumper::HttpClient` takes an answer of 10MB, and `from_json` refuses a list of more than 10,000 items in it until the caller passes a larger number." The code: "`too_many_items{"JUMPER-JSON-0007"}`: The lists of the text hold more items than `JsonLimits::list_items`. For `Json::parse` the members of objects count too. Details: `limit`." | Row 28 | A caller of `from_json` who reads a long list, from a file of his own or from another service, sets the field |
| 6 | `driver.hpp`, "What every driver promises", a new line. Also `SqlAddress::max_answer_size` and `SqlFailure::Kind::answer_too_large` | | "A driver keeps an answer within `SqlAddress::max_answer_size`. It counts while it reads: the bytes of each value as it arrived, some bytes for each row, and some for each column of each row, a null too. So a row without a value and a column without a byte count as the memory that they take. When the count is over the limit it reads no further, and answers with a failure of the kind `answer_too_large`, with `answered` as false and `after` as `lost`: the rest of the answer is still on the connection. Its header says what a row and a column cost, how far an answer can pass the limit before the driver looks, and what it cannot limit." The field: "`jumper.datasource.max-answer-size`, in bytes: the most that one answer of a session may hold, for every session that is opened with this address. 0: the pool gave no limit, and the driver keeps none." | Row 15 | A driver from outside must count. One that does not has no limit, and nothing tells its user |
| 7 | `postgres.hpp`, "What the driver does for the pool", a new line | | "An answer is counted against `jumper.datasource.max-answer-size` after every 16 rows, and at its end: the bytes of each value as PostgreSQL sent it, 24 bytes for each row, and 64 bytes for each column of each row, a null too. So a row of 10 columns with 200 bytes of values counts 864 bytes, and 10MB holds about 12,000 such rows. An answer can pass the limit by 15 rows. So 16 rows of 8 MB take 128 MB before the first count. One row has no limit: PostgreSQL's client library hands a row over whole, and one value can have 1 GB. Keep such a value out with a rule of the table, or read it in parts with `substring`." | Row 15, and its second sentence about one huge row | The default holds fewer rows than its name suggests: section 4. 16 large rows pass before the first count |
| 8 | `sql.hpp`, the settings of the pool, a new line, and a code | | "`jumper.datasource.max-answer-size`, 10MB, and at least 1KB: the most that the answer to one statement may hold, as the driver counts it: its header says how. 0.1 reads an answer whole, so without a limit one statement can take the memory of the process. A larger answer throws JUMPER-SQL-0018, and the pool drops that connection. The limit is for each statement: every connection of the pool can hold one such answer at the same moment, and the rows that a call builds from it come on top. Spring Boot has no such setting. Write `limit` in a statement whose answer grows with the table." The code: "`answer_too_large{"JUMPER-SQL-0018"}`", with `answered` as `no` and the detail `limit` | Row 15 | A statement with a large answer fails until the setting is raised |
| 9 | `telemetry.hpp`, at `otel.bsp.max.queue.size` | "the spans that wait. A span that finds the queue full is dropped at once and counted." | "the spans that wait. The texts of their attributes take at most 8MB together, whatever this setting says: 2,048 spans with 128 texts of 1024 bytes each would take 256MB. A span that finds the queue full, by either count, is dropped at once and counted, as `queue_full`." | Row 23 | A service with long texts in its spans loses spans sooner than the count says. The counter shows it |

Rows 6 and 7 stand in the two headers that D-86 also changes.

Smaller words that follow from the rows above, so that no sentence of these headers is untrue:

- `json.hpp`, at `JsonLimits`: "The server of the web starter sets it from `server.max-json-nesting`" goes on with "and
  `server.max-json-list-items`."
- `json.hpp`, rule 6: "a value over the limit" is now "a value over a limit".
- `json.hpp`, at `json_refused`: "Its faults are the codes above" goes on with ", and JUMPER-JSON-0007."
- `json.hpp`, line 2: "the nesting limit of WEB-07" is now "two limits of WEB-07".
- The line "Records:" at the top of `http.hpp`, `json.hpp`, `sql.hpp`, `driver.hpp` and `postgres.hpp` names this record, and D-86 and D-89
  where they apply.
- `driver.hpp` includes `<cstddef>`, for the type of the new field.
- `http.hpp`, S7: "when the header lines pass these rules and L2" is now "when the header lines pass these rules, and a `content-length`
  passes L2 and fits in what L8 has left at that moment". Without it the server would invite a body that it then refuses.
- `web.hpp`, the 400s that have no entry in `errors`: "A body that is no JSON, a body over a limit of the reader (JUMPER-JSON-0005 for its
  nesting, JUMPER-JSON-0007 for the items of its lists), and a body whose outermost value is of the wrong kind give 400 too, and have no entry."
  The sentence named the text that is no JSON and the wrong outermost value. With
  JUMPER-JSON-0007 it was incomplete, and JUMPER-JSON-0005 was missing before.
- `json.hpp`, rule 2, goes on: "`Json::parse` counts each member of an object as an item too, because it keeps every member." And at
  `JsonLimits::list_items`: "The members of an object do not count in `from_json`: a struct has a fixed number of fields, and a member that no
  field has is not kept. `Json::parse` keeps every member, so there each member counts as an item." And after the reason: "It holds for every
  text that is read, also for the answer of another service: `jumper::HttpClient` takes an answer of 10MB, and `from_json` refuses a list of more
  than 10,000 items in it until the caller passes a larger number."
- `sql.hpp`, "A connection that broke": "A connection that broke. After JUMPER-SQL-0011, after JUMPER-SQL-0018, and after JUMPER-SQL-0010 with
  `answered` as `no`, a kept connection is of no more use. Every later statement on it throws JUMPER-SQL-0004 (`why` is `lost`), and nothing is
  sent: take a new connection. A transaction that was open on it is not committed: the database undoes it when the connection closes. The one
  exception is the `commit` of "Giving it back"." JUMPER-SQL-0018 was missing, and nothing said what becomes of the transaction.

## 8. The new contract, WEB-12

WEB-07 says: "Header, body, stream, nesting and time limits are on by default. One unit over the limit is refused." It is about one request.
Nothing says that the service lives. There were two ways to close that. The owner took the first, and it is in `docs/spec/03-contracts.md`:

- **A new WEB-12, recommended:** "The server holds at most `server.max-total-request-body-size` of request bodies at one moment. What does not
  fit is refused with 503, and the next request is answered." Its test is the check of issue #24. The first form of this record said that
  requests "cannot end the service by their size". Section 6 shows that this is false: many small bodies with full lists, a large item, ten
  answers and a mix remain. So the
  contract now says what the limit counts, and no more.
- Or add "the bodies of all requests together" to the list of WEB-07. Then the test of WEB-07 grows, and "one unit over" needs a load of many
  requests to show.

DATA has no contract for the size of an answer. This record proposes none: the limit is a setting with a code, and DATA-03 lists kinds of
failure of the database, which this is not.

## 9. What is built, and what is not

Built with issue #24, in the slice:

- `server.max-total-request-body-size`: the count as the bytes arrive, the 503 with `retry-after: 1`, the early answer, and the log line. Section 6 has
  the measurements. The tests are in `libs/http/tests/server_test.cpp`.
- `server.max-json-list-items` and `JsonLimits::list_items`. `jumper::Json` is built too, and `Json::parse` counts members.

What the build found out about the words of section 7:

- "L2 is looked at first, so a body over both limits gets 413" holds for a body with a `content-length`. A body in chunks does not say how large it
  will be. When its bytes stop fitting in L8 before a size line goes over L2, it gets 503, and then 503 again for as long as the server is full.
  **A proposal to the owner, who signs `http.hpp`.** Nothing is changed there yet. In L8 this sentence would stand in its place: "L2 is looked at
  first, so a body whose `content-length` is over both limits gets 413. A body in chunks gets the answer of the limit that it passes first."
- A program that sets `server.max-request-body-size` above 8MB, and nothing else, does not start: the other limit keeps its default. The fault names
  both settings. It has JUMPER-CFG-0003 without the detail `source`, because the server does not know where a value came from.
- That fault comes when the server is built. `Application::check()` does not find it until `starter.check` of D-88 is built.
- The log line comes with a refusal. So the refusals after the last line of a burst are counted in the first line of the next burst, however late.
- The slice has no `jumper::TestClock`. The 10 seconds read the clock of the application, and the test gives the times to that part by hand.

WEB-12 (section 8) has no judge in `tests/acceptance` yet, so the score does not count it. Its check is `bench/limits/check.py`, run by hand.

Not built yet:

- `jumper.datasource.max-answer-size`. The driver of the slice has a fixed 64 MB, reports `statement_refused`, and does not read
  `SqlAddress::max_answer_size`. The setting is an unknown key to the slice, so a program that sets it does not start (CFG-04).
- The driver of the slice counts a column with the size that the compiler gives, and not with the number 64.
- **Built:** the 8 MB of the span queue. The one change in `libs/*/src` is a case for the new kind of failure in `libs/sql/src/client.cpp`,
  which the build needs.

## 10. The rest

- **The cost if we are wrong.** A default that is too small shows as 503, 400 or a failed statement with a code that names its setting. A
  default that is too large shows as the end of the process, which is today's state.
- **What would reopen it.** A run of the check of #24 that does not pass with these numbers. The loads of section 6, points 1 and 2. A
  measurement of `retry-after: 1`. A run with many small bodies that each hold a full list: then the option of section 6, point 1. CN-09, when it
  is
  built: the fixed 8MB can then follow the memory.
- **Rows for the map.** Section 7 of `01-spring-map.md`: four rows.
- **Where it shows.** `libs/http/include/jumper/http/http.hpp`, `libs/json/include/jumper/json/json.hpp`,
  `libs/sql/include/jumper/sql/sql.hpp`, `libs/sql/include/jumper/sql/driver.hpp`, `libs/postgres/include/jumper/postgres/postgres.hpp`,
  `libs/telemetry/include/jumper/telemetry/telemetry.hpp`, `libs/web/include/jumper/web/web.hpp`, and the examples
  `raise-a-limit-for-a-large-request.cpp` and `handle-a-database-failure.cpp`.
