# D-69. What is a row, and what is a value?

Proposed 2026-12-29 by the designer of issue #1, stage 1. Not closed: only the owner closes a decision.

DATA-02 says: a row maps to a described struct, and a missing or mistyped column names the column and the field.

- **Three ways to read a row.**
  1. `query<Owner>()`: a struct with a field list. Each field is read from the column with its name, as SQL spells it (D-38).
  2. `query<long long>()`: one value, from a result of exactly one column. Spring does the same.
  3. `query(function)`: the function reads each column by name with `jumper::SqlRow::get<T>`. It is Spring's `RowMapper`, without the row number.
- **Why the third way is there.** A field list holds no time point, no enum and no bytes today (D-66, need 2). Four of the five classes of
  timewarp read a `timestamptz` or a word for an enum, and they use a row function in the original too: sketch 3. Without this way
  timewarp cannot be written.
- **By name, never by position.** The order of the columns does not matter. A column that no field asks for is dropped: the probe has
  `name as extra`. Letters count as the same in small and in capitals, because PostgreSQL makes a name small and MariaDB keeps it.
- **What fits is a short list, and nothing is converted.** A bool reads a boolean. A whole number reads a whole number that fits. A
  double reads a real or a whole number. A `std::string` reads text, and a number with decimals as its digits: the probe's `balance` is
  `"10.50"`. A time point reads a moment. A `std::optional` reads a null as empty.
  *Why strict:* DATA-02 wants a mistyped column to be a fault. If a `std::string` read everything, `'soon' as opened_at` would be read without
  a word. *What a user does for another kind:* a cast in the statement, `birth_date::text`. The fault says so.
- **Every field needs its column.** Spring leaves a property alone when a class with setters has no column for it †. Here that is a fault,
  as DATA-02 asks.
- **A fault names the column, the field and the struct.** `JUMPER-SQL-0002` has the details `column`, `field`, `type`, `column_type` and `why`.
  With a row function there is no field, so the fault names the column only.
- **A time is a moment in UTC.** A time point is `timestamptz`, with microseconds. On its way in, what it holds below a microsecond is cut
  off. On its way out, a type that cannot hold the value exactly, or not at all, is refused: `std::chrono::sys_seconds` for a value with a
  fraction, and nanoseconds for the year 9999. *Why:* a value that is rounded without a word is a wrong value (D-39 says the same of a
  duration). A `timestamp` without a zone is refused as a time point, because it names no moment.
- **A null has a type.** An empty `std::optional<long long>` is sent as a null whole number. PostgreSQL refuses a null of no type in
  `:id is null`. So `param("id", std::nullopt)` does not compile.
- **A date, a time of day, an interval, a UUID, an array and JSON are text in 0.1,** with a cast in the statement. PetClinic's
  `birth_date` is `"2010-09-07"`, which is also what its API sends: sketch 8. *To add a kind later:* one more value of `SqlValue::Kind`,
  which every driver must then know. It is the one addition here that is not free.
- **A row is flat.** A field that is a list or another struct is a fault. Spring Data JDBC's aggregates are tier 3.
- **The whole answer is read.** There is no cursor and no stream of rows. *The cost:* a result of a million rows is a million rows in
  memory. *To add it later:* a fourth ending beside `list`, `single` and `optional`, and one more function of a session.
- **`jumper::SqlValue` is a plain struct,** with a kind and three places for the value. A driver's author fills it without a template
  (TL-06). A user meets it only for a column whose kind is not known before.

## What this needs from a signed header

1. **`describe.hpp`: a field that is a moment in time.** *Asked:* `std::chrono::system_clock::time_point`, or any `std::chrono::sys_time`, as a kind
   of field, with a text form for JSON and for settings. D-66, need 2, asks the same for JSON. *Without the change:* a row with a time is
   read by a function, and its fault names the column and no field. The probe reads `opened_at` that way (sketch 5), so the judge's
   stricter answer, which wants `openedAt` in the fault, is not met. Nothing in `sql.hpp` changes when the kind arrives: the reader walks
   the table of the list.
2. **`describe.hpp`: a field of bytes.** *Asked:* `std::vector<std::byte>`. *Without the change:* a `bytea` column is read by a function.
3. **A struct that cannot be a row is found when the statement runs,** and not when the file compiles. *Asked:* nothing now. The table of
   a field list is public to the readers, and a check while the file compiles needs a walk of it that `json.hpp` has for enums. It can
   be added to `sql.hpp` without a change elsewhere.

- **The cost if we are wrong.** Too strict: users write many casts. Then one kind after the other is added. Too loose cannot be taken back.
- **What would reopen it.** PetClinic, if its dates as text hurt. The MariaDB driver, whose `datetime` has no zone.
- **Rows for the map:** a field without a column; kinds that are text in 0.1; no conversion.
- **Where it shows:** `jumper::SqlRow`, `jumper::SqlValue` and the top of `<jumper/sql/sql.hpp>`.
