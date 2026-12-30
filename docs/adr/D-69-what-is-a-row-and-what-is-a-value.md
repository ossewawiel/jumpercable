# D-69. What is a row, and what is a value?

Proposed 2026-12-29 by the designer of issue #1, stage 1.
Changed again the same day, after a critic, two newcomers and a fact checker tried the headers: the changes carry the word *Review*.
The facts behind them are in `docs/research/08-data-access-facts.md`, cited here as 08 with the number of a row.
Not closed: only the owner closes a decision. The owner signed the headers of jumper-sql on 2026-12-29, and allowed a change to `describe.hpp`
to be prepared: D-74 has it, and D-83 decided it on 2026-12-30. The same day the owner allowed one more change to be prepared: a struct that no row can
fill is refused while the program compiles (issue #17).

DATA-02 says: a row maps to a described struct, and a missing or mistyped column names the column and the field.

- **Three ways to read a row.**
  1. `query<Owner>()`: a struct with a field list. Each field is read from the column with its name, as SQL spells it (D-38).
  2. `query<long long>()`: one value, from a result of exactly one column. Spring does the same.
  3. `query(function)`: the function reads each column by name with `jumper::SqlRow::get<T>`. It is Spring's `RowMapper`, without the row number.
- **Why the third way is there.** A field list held no time point, no enum and no bytes when this was written (D-66, need 2). D-83 adds the first and the last. Four of the five classes of
  timewarp read a `timestamptz` or a word for an enum, and they use a row function in the original too: sketch 3. Without this way
  timewarp cannot be written.
- **By name, never by position.** The order of the columns does not matter. A column that no field asks for is dropped: the probe has
  `name as extra`. Letters count as the same in small and in capitals, because PostgreSQL makes a name small and MariaDB keeps it.
- **What fits is a short list, and nothing is converted.** A bool reads a boolean. A whole number reads a whole number that fits. A
  double reads a real or a whole number. A `std::string` reads text, and a number with decimals as its digits: the probe's `balance` is
  `"10.50"`. A time point reads a moment. A `std::optional` reads a null as empty.
  *Why strict:* DATA-02 wants a mistyped column to be a fault. If a `std::string` read everything, `'soon' as opened_at` would be read without
  a word. *What a user does for another kind:* a cast in the statement, `birth_date::text`. The fault says so.
  - *Review: a `float` reads a column of single precision, and no other.* The first version gave it any real number: 1e300 became
    infinity. A real number has a width now, as a whole number has.
  - *Review: no double reads a number with decimals,* and the header says it in those words. PostgreSQL gives `numeric` for `sum` of a
    `bigint` column, for `avg` and for `extract` (08, section 5): `postgres.hpp` names them, with the cast.
- **Review: a type without a kind has a kind of its own, `other`.** The first version had no word for a `date`, an interval, an array or
  the nothing that `pg_sleep` gives. A driver then had two bad choices: call it text, so that a `std::string` read a date without the cast
  that the header promises, or fail the statement for a column that nobody asked for. With `other`, the value is the text that the
  database wrote, only `get<jumper::SqlValue>` reads it, and every other read is a fault with `why` as `kind`.
- **Review: the columns are checked once for a result, before its rows.** A driver says the kind and the width of each column. So a
  column that is missing or of the wrong kind is a fault also when the result has no row, or only nulls: the first version found it at
  the first value, which can be in production. A row function has no such check, because nothing says what it will read. The header says
  to test it with a row. One check a row function does get: `row.get<std::optional<T>>` looks at the kind of the column before it looks at
  the value, so a column of text that is read as a whole number is a fault in a row where it is null too.
- **"Nothing is converted" is a rule for the library, and not for the database.** PostgreSQL rounds a double on its way into a column of
  whole numbers, and into `numeric` (08, section 5). The library cannot see that, so the rule in `sql.hpp` speaks of the library alone,
  and `postgres.hpp` says where the database rounds.
- **Every field needs its column.** Spring leaves a property alone when a class with setters has no column for it, and throws for a
  parameter of a constructor or a record (08, S-3). Here it is a fault in each case, as DATA-02 asks.
- **A struct that no row can fill does not compile** (issue #17; the owner allowed the preparation on 2026-12-30). No column fills a
  `std::vector`, a duration or another struct, also inside a `std::optional`. Such a struct compiled in `query<T>()`, and then every call
  threw `JUMPER-SQL-0002` with `why` as `field`. A newcomer who wrote a service from the headers alone met that trap (D-83, section 10).
  Now the compiler says it, in the line of the call, and `field` is no longer a `why`.
  *What stays allowed:* a field that the list skips, a `std::vector<std::byte>`, and the same struct with `param_source`, which reads only the
  fields that the statement names. A function for the row takes it too. `examples/checks/struct_that_a_row_fills.cpp` holds each of these.
  *The cost:* no program that works stops compiling, because each such call threw. A program that has the call in code that never runs does.
- **A fault names the column, the field and the struct.** `JUMPER-SQL-0002` has the details `column`, `field`, `type`, `column_type` and `why`.
  With a row function there is no field, so the fault names the column only.
- **A time is a moment in UTC.** A time point is `timestamptz`, with microseconds. On its way in, what it holds below a microsecond is cut
  off. On its way out, a type that cannot hold the value exactly, or not at all, is refused: `std::chrono::sys_seconds` for a value with a
  fraction, and nanoseconds for the year 9999. *Why:* a value that is rounded without a word is a wrong value (D-39 says the same of a
  duration). A `timestamp` without a zone is refused as a time point, because it names no moment.
- **Review: every session counts in UTC, from its login on.** The first version said nothing of the time zone of a session, and the
  database uses it whenever a moment becomes a day or a time without a zone. With a session in New York, the day `2010-09-07` went into a
  `date` column as `2010-09-06`, and `where day = :day` found no row (08, section 5). Every driver now promises UTC, and says in its header
  what else it sets at the login: `postgres.hpp` has four settings. So a `std::chrono::sys_days` finds its day, and a `timestamp` column
  that this driver wrote holds UTC.
- **A null has a type.** An empty `std::optional<long long>` is sent as a null whole number. PostgreSQL refuses a null of no type in
  `:id is null` (08, section 5). So `param("id", std::nullopt)` does not compile.
- **Review: the C++ type of a whole number decides its width.** The first version sent every whole number as 64 bits. PostgreSQL then
  refuses everyday calls: `left(name, :n)`, `current_date - :n`, `make_interval(days => :n)`, `round(x, :n)` and more (08, section 5).
  Now a type of at most 32 bits with a sign travels as 32 bits, and every wider one as 64: `int` is `integer`, `long long` is `bigint`.
  PostgreSQL's JDBC driver does the same with `setInt` and `setLong`. `jumper::SqlValue` has the field `width` for it.
  *The cost:* two values of 32 bits are multiplied in 32 bits, so `:a * :b` can fail where the result needs more. And a `std::size_t` or a
  `long long` still needs `:n::int` in those calls. `postgres.hpp` lists the calls and says both. A `long` is 32 bits on Windows and 64 on
  Linux, so one statement can need the cast on one of them only: the header says to use `int` or `long long`.
  *The other way:* keep 64 bits and write the rule of the cast. It has no overflow, and it makes the commonest C++ whole number, `int`,
  fail in the commonest calls.
- **A date, a time of day, an interval, a UUID, an array and JSON are text in 0.1,** with a cast in the statement. PetClinic's
  `birth_date` is `"2010-09-07"`, which is also what its API sends: sketch 8. A text that does not fit its cast is a failure of a kind
  of its own, `value_refused` (D-70).
- **Review: what a driver must know from the start.** A new kind is not free later, so the set was decided now. Six kinds go in:
  `boolean`, `integer`, `real`, `text`, `bytes` and `timestamp`. Eight come back: those, `decimal` and `other`. A driver answers a kind
  that it does not know with a failure, and never guesses. So a kind that is added later, such as a date, reaches only a driver that
  can take it, and an older driver refuses it aloud. `param` takes no `jumper::SqlValue` any more: it was the one way to send a kind
  that the list of C++ types does not have.
- **Review: two values that were cut or changed without a word are refused.** A text with a zero byte throws `JUMPER-SQL-0001`: the text
  format of PostgreSQL's client library ends a value at that byte (08, P-12). A `std::vector<unsigned char>` does not compile as a value: it
  went as a list of numbers.
- **Review, not changed: money.** No C++ type sends an exact number with decimals. A text with `::numeric` does, and `postgres.hpp` says
  so: a double is rounded to 15 digits on its way into `numeric` (08, section 5).
- **A row is flat.** A field that is a list or another struct is a fault. Spring Data JDBC's aggregates are tier 3.
- **The whole answer is read.** There is no cursor and no stream of rows. *The cost:* a result of a million rows is a million rows in
  memory. *To add it later:* a fourth ending beside `list`, `single` and `optional`, and one more function of a session.
- **`jumper::SqlValue` is a plain struct,** with a kind, three places for the value, and the width. A driver's author fills it without a
  template (TL-06), and so does a test with a driver of its own. A user meets it only for a column whose kind is not known before.

## What this needs from a signed header

1. **`describe.hpp`: a field that is a moment in time.** *Asked:* `std::chrono::system_clock::time_point`, or any `std::chrono::sys_time`, as a kind
   of field, with a text form for JSON and for settings. D-66, need 2, asks the same for JSON. *Without the change:* a row with a time is
   read by a function, and its fault names the column and no field. The probe reads `opened_at` that way (sketch 5), so the judge's
   stricter answer, which wants `openedAt` in the fault, is not met. Nothing in `sql.hpp` changes when the kind arrives: the reader walks
   the table of the list.
2. **`describe.hpp`: a field of bytes.** *Asked:* `std::vector<std::byte>`. *Without the change:* a `bytea` column is read by a function.
3. **A struct that cannot be a row is found when the statement runs,** and not when the file compiles. *Asked:* nothing when this was written. The owner allowed the change to be prepared on 2026-12-30 (issue #17). The table of
   a field list is public to the readers, and a check while the file compiles needs a walk of it that `json.hpp` has for enums. It can
   be added to `sql.hpp` without a change elsewhere.

- **The cost if we are wrong.** Too strict: users write many casts. Then one kind after the other is added. Too loose cannot be taken back.
- **What would reopen it.** PetClinic, if its dates as text hurt. The MariaDB driver, whose `datetime` has no zone.
- **Rows for the map:** a field without a column; kinds that are text in 0.1; no conversion; the width of a whole number.
- **Where it shows:** `jumper::SqlRow`, `jumper::SqlValue` and the top of `<jumper/sql/sql.hpp>`.
