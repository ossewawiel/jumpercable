# D-87. What keeps large requests and answers out of memory?

Proposed 2027-01-02 by the designer of issue #26, which also designs the limit that issue #24 asks for. Nothing here is decided: only the owner
closes it, and the six headers that it changes are signed (D-09).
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
| L8, new | `server.max-total-request-body-size` | 8MB | 503 for the body that does not fit | All bodies that the server holds at one moment, in bytes |
| L3, a second number | `server.max-json-list-items` | 10000 | 400 | The items of all lists in one body. `JsonLimits::list_items` for a caller of `from_json` |
| New | `jumper.datasource.max-answer-size` | 10MB | The call throws JUMPER-SQL-0018, and the connection is dropped | The answer to one statement, in bytes, as the driver counts it |
| No setting | | 8MB | The span is dropped and counted, as `queue_full` | The texts of the attributes of all spans that wait |

None can be switched off, as the owner decided for every limit of the server (D-64). Each can be made larger.

## 2. All bodies together (issue #24)

- **The name.** `server.max-total-request-body-size`. It sits beside `server.max-request-body-size`, and the word `total` is the difference.
  `server.max-request-bodies-size` was the other candidate: one letter from the name of the limit for one body, so a typing mistake sets the
  wrong one, and both are valid.
- **What counts.** The bytes of each body, after the chunks are joined, from the moment the server knows of them until the request is answered
  or its connection closes. A body with a `content-length` counts whole from its header lines on. So the server knows at once whether a body
  fits, and answers before it reads one that does not. A chunked body counts chunk by chunk.
- **What the client gets: 503.** The request is sound, and the same request fits a moment later. 413 would say that the body is too large, and
  a client does not send such a request again. 429 is about one caller. A full plain pool answers 503 already (`web.hpp`). The server
  closes the connection as after every refusal.
- **What the log says.** One warning when the refusing begins, and then at most one every 10 seconds, each with the count since the line before:
  `JUMPER-HTTP-0005`, with `limit`, `held` and `refused`. A line for each refused request would let a stranger fill the log.
- **The default, 8MB.** Section 6 has the sum. The options:

| | The default | Its price |
|---|---|---|
| **A, recommended** | 8MB, the same on every machine | A large server takes 8 bodies of 1 MB at one moment, and answers 503 to the ninth, with memory to spare. Its operator sets one line, and the log line names the setting |
| B | A part of the memory that the program may use, such as one sixteenth, and at least 8MB | A test passes on a large machine and the same program refuses in a small container. "The memory that the program may use" is rule CN-09 of `docs/research/04-cloud-footprint.md`, which is planned for gate G2 and not built |
| C | 64MB | 64 bodies of 1 MB end a container of 128 MiB, as today |

- **What the limit does not do.** It counts bodies, and not the copies. It does not stop one caller from filling it: eight connections that each
  announce 1 MB and then send slowly hold the whole limit for `server.body-timeout`, 30 seconds, and every other request with a body gets 503
  in that time. Requests without a body go on. So the limit turns the end of the process into refusals. A limit for each caller belongs to
  a proxy, or to a later record.
- **A value smaller than `server.max-request-body-size`** is refused at the start: no body of the allowed size could ever fit.

## 3. The items of lists (row 28)

- **What counts.** The items of all lists of one text, together. `[[1,2],[3]]` has five. The members of an object do not count: a struct has a
  fixed number of fields, and a member that no field has is checked and not kept.
- **Why a count of items, and not of all values.** The row proposed `JsonLimits::values`. A count of every value also counts the members of
  each object, so one order with ten fields counts ten times. The memory that a stranger can force is the number of items times the size of
  an item. So the name says items: `JsonLimits::list_items` and `server.max-json-list-items`.
- **A list that no field has counts too.** The limit is then one of the text alone, and a test needs no struct to say what is refused.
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
| 25, 40 or 60 names of 1 MB | 8 bodies. The others get 503 before the server reads them | 19 + 8 x 5.3 = about 62 MiB |
| 200 names of 100 kB | 80 bodies, 8 MB | The same, about 62 MiB |
| A list of `{}` in 40 bodies of 1 MB | 8 bodies. Each reader stops at item 10,001 | 19 + 8 for the bodies + 8 x 10,000 x (20 + the size of an item). With an item of 100 bytes: about 37 MiB |

So each load of the check fits, with room to spare. **These sums are calculations from measurements of single loads. No run had the limits.**

What does not add up, and the owner should know it:

1. **Many small bodies, each with a full list.** 10,000 `{}` are 30 kB. 8 MB hold about 280 such bodies, and each builds 10,000 items: about 335 MB with
   an item of 100 bytes, if all are read at the same moment. For every byte of such a body the reader builds 40. The limit of items bounds one
   body, and not all of them. A plain handler is bounded by its threads: 20 bodies at a time on one CPU, so 24 MB. **An awaiting handler that
   takes a list, on a route without a login, is not bounded.** The check of #24 does not have this load.
2. **A large item.** The sum grows with the size of the struct in the list. An item of 1 kB takes ten times the figure above.
3. **Ten large answers at once:** section 4.
4. **All at once.** Each limit stands for itself. The worst of each at the same moment does not fit 128 MiB, and nobody measured a mix.

A bound that holds for every mix counts what the process really holds, and refuses before the container ends it. That is rule CN-09, at gate
G2. This record does not build it. It makes the four known ways to end a small service refusals, and says which remain.

A repair for point 1 that stays with counting: the reader charges what it builds to L8, so a list counts with the size of its items. It needs the
size of an item in the tables of a field list, which `describe.hpp` does not hold, and a count inside the reader. **Not proposed now.** The
owner may ask for it before 0.1.

## 7. The exact words

| # | Header | The words now | The exact words | The reason | The price |
|---|---|---|---|---|---|
| 1 | `http.hpp`, a new limit after L7 | | "L8. `server.max-total-request-body-size`, 8MB: the bodies of all requests that the server holds at one moment, together, in bytes after the chunks are joined. A body with a `content-length` counts with that length from its header lines on, and a chunked body counts chunk by chunk. Both count until the request is answered or its connection closes. A body that does not fit in what is left: 503, and the server answers before it reads a body whose `content-length` already says so. The request is sound and the server is full, so a client may send it again. A request without a body always fits. The server logs a warning with JUMPER-HTTP-0005 when it begins to refuse, and then at most one every 10 seconds. A value smaller than L2 is refused at the start. The limit counts the bodies, and not the copies that a program makes of them: a text that goes from a body into a field and on to a database is held several times while its handler runs." | Issue #24, section 2 | Honest requests get 503 while the server is full. One caller can fill it |
| 2 | `http.hpp`, L7, the last sentence | "Each connection may hold one body of L2 before any login runs: 8 GB by default." | "Each connection may hold one body of L2 before any login runs, and L8 limits those bodies together." | With L8 the 8 GB are no longer true | None |
| 3 | `http.hpp`, L3 | "`server.max-json-nesting`, 1000: for a body that the library reads for a handler, when it reads it, which is after the middleware. One more: 400. A handler that calls `jumper::from_json` itself passes its own `jumper::JsonLimits`, which is 1000 too unless it says otherwise." | "`server.max-json-nesting`, 1000, and `server.max-json-list-items`, 10000: for a body that the library reads for a handler, when it reads it, which is after the middleware. One more of either: 400. A handler that calls `jumper::from_json` itself passes its own `jumper::JsonLimits`, which has the same two numbers unless it says otherwise." | Row 28 | A body with more than 10,000 items gets 400 until the number is set |
| 4 | `http.hpp`, the sentence before S1, and the codes | "the limits L1, L2 and L4 refuse" | "the limits L1, L2, L4 and L8 refuse". And a code: "`bodies_over_limit{"JUMPER-HTTP-0005"}`: The bodies of the requests together are over `server.max-total-request-body-size`, and the server answers 503 to a body that does not fit. It is a warning in the log, and no call throws it. Details: `limit`, `held` (the bytes of the bodies that the server held at that moment) and `refused` (the requests that it refused since the line before)." | What the log says | None |
| 5 | `json.hpp`, `JsonLimits`, rule 2 and the codes | "A value may sit inside `JsonLimits::nesting` lists and objects, and one more is refused." | The rule goes on: "The lists of one text may hold `JsonLimits::list_items` items together, and one more is refused." The field: "`std::size_t list_items = 10000;` How many items the lists of one text may hold together. `[[1,2],[3]]` has five: two lists and three numbers. One more than this is refused, when the reader comes to it. A list that no field has counts too: the limit is one of the text, and not of the struct. The members of an object do not count." With three sentences on why it is there. The code: "`too_many_items{"JUMPER-JSON-0007"}`: The lists of the text hold more items than `JsonLimits::list_items`. Details: `limit`." | Row 28 | A caller of `from_json` who reads a long list from a file of his own sets the field |
| 6 | `driver.hpp`, "What every driver promises", a new line. Also `SqlAddress::max_answer_size` and `SqlFailure::Kind::answer_too_large` | | "A driver keeps an answer within `SqlAddress::max_answer_size`. It counts while it reads: the bytes of each value as it arrived, and some bytes for each row, so that rows without a value count too. When the count is over the limit it reads no further, and answers with a failure of the kind `answer_too_large`, with `answered` as false and `after` as `lost`: the rest of the answer is still on the connection. Its header says what a row costs, how far an answer can pass the limit before the driver looks, and what it cannot limit." The field: "`jumper.datasource.max-answer-size`, in bytes: the most that one answer of a session may hold, for every session that is opened with this address. 0: the pool gave no limit, and the driver keeps none." | Row 15 | A driver from outside must count. One that does not has no limit, and nothing tells its user |
| 7 | `postgres.hpp`, "What the driver does for the pool", a new line | | "An answer is counted against `jumper.datasource.max-answer-size` after every 16 rows: the bytes of each value as PostgreSQL sent it, and 24 bytes for each row. So an answer can pass the limit by 15 rows. One row has no limit: PostgreSQL's client library hands a row over whole, and one value can have 1 GB. Keep such a value out with a rule of the table, or read it in parts with `substring`." | Row 15, and its second sentence about one huge row | None. It says what the slice does, with the number from the setting |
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

## 8. A contract that may be needed

WEB-07 says: "Header, body, stream, nesting and time limits are on by default. One unit over the limit is refused." It is about one request.
Nothing says that the service lives. Two ways to close that, and **neither is written into `docs/spec/03-contracts.md`:**

- **A new WEB-12, recommended:** "Requests that are sent at the same moment cannot end the service by their size: what does not fit is refused
  with 503, and the next request is answered." Its test is the check of issue #24.
- Or add "the bodies of all requests together" to the list of WEB-07. Then the test of WEB-07 grows, and "one unit over" needs a load of many
  requests to show.

DATA has no contract for the size of an answer. This record proposes none: the limit is a setting with a code, and DATA-03 lists kinds of
failure of the database, which this is not.

## 9. Not built yet

- `server.max-total-request-body-size`, the 503 and the log line. The server of the slice holds every body.
- `server.max-json-list-items` and `JsonLimits::list_items`. The reader of the slice counts no items. Until it does, the test of the example
  `raise-a-limit-for-a-large-request.cpp` would fail: the examples are type-checked and do not run.
- `jumper.datasource.max-answer-size`. The driver of the slice has a fixed 64 MB, reports `statement_refused`, and does not read
  `SqlAddress::max_answer_size`. Each new setting is an unknown key to the slice, so a program that sets one does not start (CFG-04).
- **Built:** the 8 MB of the span queue. The one change in `libs/*/src` is a case for the new kind of failure in `libs/sql/src/client.cpp`,
  which the build needs.

## 10. The rest

- **The cost if we are wrong.** A default that is too small shows as 503, 400 or a failed statement with a code that names its setting. A
  default that is too large shows as the end of the process, which is today's state.
- **What would reopen it.** A run of the check of #24 that does not pass with these numbers. The load of section 6, point 1. CN-09, when it is
  built: the fixed 8MB can then follow the memory.
- **Rows for the map.** Section 7 of `01-spring-map.md`: four rows.
- **Where it shows.** `libs/http/include/jumper/http/http.hpp`, `libs/json/include/jumper/json/json.hpp`,
  `libs/sql/include/jumper/sql/sql.hpp`, `libs/sql/include/jumper/sql/driver.hpp`, `libs/postgres/include/jumper/postgres/postgres.hpp`,
  `libs/telemetry/include/jumper/telemetry/telemetry.hpp`, and the examples `raise-a-limit-for-a-large-request.cpp` and
  `handle-a-database-failure.cpp`.
