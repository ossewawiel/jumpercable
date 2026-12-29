# D-67. How does a user run SQL?

Proposed 2026-12-29 by the designer of issue #1, stage 1. Changed the same day, after a newcomer wrote a program from the headers alone.
Changed again the same day, after a critic, two newcomers and a fact checker tried the headers: the changes carry the word *Review*.
The facts behind them are in `docs/research/08-data-access-facts.md`, cited here as 08 with the number of a row.
Closed in part on 2026-12-29: only the points directly under the owner's answer. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-29:** "Yes to all the questions", to eight questions with a recommendation each, and to the signature of the headers of jumper-sql.

- `single()` and `optional()` keep their names, although they treat a null value in another way than Spring does.

The rest of this record is the proposal. Only the points above are decided.

- **The proposal.** A statement is one chain: `db.sql("...").param("id", id).query<Owner>().list()`. The names are those of Spring's
  [`JdbcClient`](https://docs.spring.io/spring-framework/reference/data-access/jdbc/core.html#jdbc-JdbcClient): `sql`, `param`, `query`, `list`, `single`,
  `optional`, `update`. `param_source(object)` is its `paramSource`. A class asks for `jumper::SqlClient` in plain code, and for
  `jumper::AwaitingSqlClient` in awaiting code. Both use one pool and one driver (D-30, D-53).
- **Why Spring's names.** `01-spring-map.md` already says "Keep" for `JdbcClient`. Each of the seven calls does here what it does there, except
  where the map has a row of its own that says "Change", so the name is a promise that holds (D-28). *Review:* a null value is the case that
  an agent meets first. Spring's `single` throws for one, and its `optional` is empty for one (08, S-2). Here the type decides:
  `query<std::string>()` throws for a null value with both calls, and `query<std::optional<std::string>>()` reads it as an empty value with
  both. *Why:* an empty answer of `optional()` then has one meaning, no row, and a null that nobody expected is found. The owner decided that
  the names stay. timewarp, the first judge, uses exactly these calls: sketches 1 to 4 of `examples/sketches/sql.cpp`
  are its five classes, call for call. An agent that knows Spring writes the chain without a look at the header.
- **Why a chain, and not one call with everything.** `db.list<Owner>("...", {{"id", id}})` is fewer classes. It was not chosen for three
  reasons. The guess of an agent is the chain. A value of any type in a braced list needs a type of its own, which the chain does not.
  And a statement that gets one value only sometimes is a chain that stops and goes on, as `SummaryEventRepository` of timewarp does.
- **Two forms, as twins.** `SqlClient`, `SqlStatement`, `SqlQuery<T>` and `SqlConnection` each have an awaiting twin with the same calls.
  In the awaiting twin, each call that goes to the database gives a `jumper::Task`. `HttpClient` and `AwaitingHttpClient` do the same (D-63).
  *The other way,* one template with a parameter for the form, halves the text of the header. The compiler would then name
  `jumper::SqlStatementOf<jumper::detail::awaiting>` in every message, and each comment would say "or a task of it". Twins read better.
- **A task owns its statement.** `list()` of the awaiting form copies the text and the values into the task. So
  `return db_.sql("...").param("id", id).query<Owner>().list();` from a plain function is safe, and so is `jumper::all` over two
  statements (sketch 8). Trial 5, point 11, found the wrapper that dies before its work starts. This form has no such wrapper.
  *Review:* one thing still dies early. A row function is copied into the task, and what it took by reference is not. The header says
  so at `AwaitingSqlQuery`.
- **A statement is a value.** A copy has its own values. It may run more than once. `param` changes it and returns it, so a statement
  can be kept in a variable and given a value later.
  *Review:* the first version had no rule for a second `param_source`, and its data could not hold one. Now a `param` goes before a field
  of an object whichever came first, a second `param` with one name replaces the first, and a second `param_source` replaces the first
  object. So a statement is made once and runs for each object of a loop: `examples/query-a-database.cpp` does it for the lines of an order.
- **A statement that never runs is a warning, at every length of the chain.** In a chain, `param`, `param_source` and `timeout` hand the
  statement on as a value, so `db.sql("delete ...").param("id", id);` without `update()` warns like `db.sql("delete ...");` does. On a
  statement with a name they return a reference, and `statement.param("id", id);` is silent. The newcomer found the first form silent:
  it returned a reference in both cases. *The cost:* two forms of each of the three calls in the header.
- **What cannot be kept does not compile.** A `jumper::SqlRow` cannot be copied, so it does not leave its function. A statement on a
  connection that nobody keeps, `db.connection().sql(...)`, does not compile. A row function that returns nothing or a task gets a
  sentence. A column is read by its name: `row.get<long long>(0)` took the 0 for a null pointer, and is refused now.
- **`update()` runs any statement.** It drops rows that come back. So one call runs `begin`, a `call`, and a `select` that is run for what
  it does. Spring's `update` on PostgreSQL fails for a statement that returns rows †.
  *The cost if we are wrong:* a `select` that somebody ends with `update()` by mistake returns 0 and no error. The compiler warns when
  a `query` is not ended, and `[[nodiscard]]` stands on `list`, `single` and `optional`.
  - *Review: the number has one meaning.* For an `insert`, an `update` and a `delete` it is the rows that the statement added, matched or
    removed, and for every other statement it is 0. The first version said "the rows that the database reports", which is the rows of a
    `select` in PostgreSQL's client library, and only the rows whose values changed in MariaDB. A driver for MariaDB asks its server for the
    matched rows. `pay()` of the example, which reads `== 1`, then means the same on both.
  - *Review: one kind of statement is refused,* with `JUMPER-SQL-0013`: one that wants data from the program or sends a stream, such as
    PostgreSQL's `copy ... from stdin`. The critic's try of it hung.
  - *Review: the example with a lock is gone.* A lock of the session that a client statement takes stays on a connection that goes back
    to the pool. D-70 says what stays behind, and the header says it at `SqlClient::sql`.
- **A new row's id** comes back with `insert ... returning id` and `.query<long long>().single()`. Spring's `KeyHolder` is not there.
- **Two starters.** `jumper::starters::sql` has the pool and the clients. `jumper::starters::postgres` has the driver. *Why two:* a starter is
  one link target with one capability (D-15), and the starter of a driver is then one line: sketch 10. A program without a driver fails
  at the start, and the fault says that nothing gives a `jumper::SqlDriver`. *The cost:* one more word in `main`.
- **What a wrong call says.** `db.query(...)`, `db.update(...)` and `db.execute(...)`, the calls of Spring's `JdbcTemplate`, do not compile, and
  the sentence gives the chain. So do `db.begin()` and `db.transaction(...)`, with the sentence of D-71, and `param(value)` without a name
  (AG-07). `examples/wrong/sql_*.cpp` holds each.
  *Review:* five more guesses have a sentence now. A constant with SQL that was made with `auto` or as `const char*` is told to be a
  `jumper::Sql`: the newcomer's one compile error got the sentence about values from outside, which did not fit. `query<Owner>(function)` is
  told to leave the type out. A statement on an awaiting connection that nobody keeps gets the awaiting line, and no longer the plain one.
  A `std::vector<unsigned char>` is told that bytes are a `std::vector<std::byte>`: it went as a list of numbers. A time point that counts in
  fractions is refused, because its fraction was cut without a word.
- **Review: the rules stand at the calls.** The comment at the top of `sql.hpp` had grown to every rule of the module. It now has the
  example, the order of the file, six rules that hold everywhere, and for each other rule the name of the call that carries it.
- **The cost if we are wrong.** Eight classes for one idea. If the chain proves too long for the common case, a short form such as
  `db.single<Owner>("...", ...)` is an addition.
- **What would reopen it.** A judge whose data access does not fit the chain, or agents that keep writing another form.
- **Rows for the map:** the calls of `JdbcTemplate`; `update` for a statement that returns rows; `KeyHolder`; values without a name.
- **Where it shows:** `<jumper/sql/sql.hpp>`, `examples/query-a-database.cpp`, `examples/sketches/sql.cpp`.
