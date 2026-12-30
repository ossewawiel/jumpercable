# D-83. How does a struct hold a moment in time and raw bytes?

Proposed 2026-12-29 by the designer of issue #14 of this repository. Closed 2026-12-30.

**The owner's answer, 2026-12-30:** "Ja vir alles, ek teken" (yes to everything, I sign), to sixteen questions with a recommendation each, to the smaller choices
in D-75 to D-83, and to the signature of the headers in pull requests #15 and #16.

- Each of the six questions in section 11 is answered as recommended.

Where the text below says "proposal" or "recommended", that is what the owner decided. A claim with † is still from memory: check it before
somebody builds on it.

A critic read the first version the same day, ran its conversion against exact arithmetic, and tried it with eight units. What changed
after that stands under the word *Review*. The largest change is in section 1: digits below a microsecond are cut off, and no longer refused.

D-66, need 2, and D-74, section 2, need 1, ask for two more kinds of field. Without them a row with a `timestamptz` is read by a function,
its fault names no field (D-69), and JSON and settings carry neither a time nor bytes. Every header that this record touches is signed, so
the whole change goes back to the owner (D-09). Section 9 lists what changed.

**The proposal, in one example:** `examples/keep-a-time-and-bytes.cpp`.

```cpp
using Moment = std::chrono::sys_time<std::chrono::microseconds>;

struct Receipt {
    long long id = 0;
    Moment created_at;             // timestamptz in a row, "2026-12-29T10:15:30.250Z" in JSON
    std::vector<std::byte> seal;   // bytea in a row, "3q2+7w==" in JSON
};
```

Each section below gives the options, what was recommended and is now decided, and its price.

## 1. Which C++ types are a moment in time, and with which precision?

- **Recommended.** A `std::chrono::system_clock::time_point`, or another `std::chrono::sys_time` whose unit is a second or a decimal part of
  one, counted in a whole number of 64 bits with a sign: `std::chrono::sys_seconds`, `std::chrono::sys_time<std::chrono::milliseconds>`. It is
  a moment in UTC. It keeps no zone and no offset.
- **The type decides the unit and the range.** Digits below a microsecond that the type cannot hold are cut off, toward the past.
  Everything else that it cannot hold is refused, and nothing is rounded. Half a second is refused for a field in whole seconds. The
  year 9999 is refused for a field in nanoseconds, which end in 2262.
  *The reason for refusing:* D-39 refuses `90m` for a field in hours, and D-69 refuses a column that a type cannot hold.
- **Review: why digits below a microsecond are cut off.** The first version refused every moment that the type could not hold exactly.
  The critic ran it. The second column says which standard library has that unit for `std::chrono::system_clock::time_point`:

  | Unit of the field | The default of | 9 digits | 7 digits | 6 digits | `9999-12-31T23:59:59Z` |
  |---|---|---|---|---|---|
  | nanoseconds | GCC's library | read | read | read | refused |
  | 100 nanoseconds | Visual Studio's | **refused** | read | read | read |
  | microseconds | LLVM's | **refused** | **refused** | read | read |

  - Java on Linux takes nanoseconds from the clock (T-7), so an `Instant.now()` has nine digits as a rule. With GCC, `jumper::Clock::now()`
    writes nine too. A service that Visual Studio built then refused the JSON of the same service from GCC.
  - The first version said to name the unit, and named microseconds. A user who did so refused seven and nine digits with every compiler.
  - *Why a microsecond:* it is what a database holds, and where our driver cuts on the way in (D-69). So a moment that came as JSON and
    one that came through a row are the same moment.
  - *Why cut, and not round:* PostgreSQL rounds a text to the microsecond (P-1). A rounded moment can lie in the future, and
    `23:59:59.9999995` would become the next day. A cut moves a moment by less than a microsecond, and only toward the past.
  - *The rule in one line,* in `detail::moment_count`: of what a tick of the type cannot hold, less than a microsecond is cut off, and a
    microsecond or more is refused. So `10:15:30.000000700` is `10:15:30` in a field of whole seconds, and `10:15:30.0007` is refused there.
  - *What holds it:* the static assertions of `examples/checks/moment_in_a_field.cpp`, which every compiler of the build checks: each
    unit, the first and the last moment of each type, one tick beyond, and the second before 1970. The real functions were also compared
    with exact arithmetic for 1,208,574 moments in eight units, with no difference.
- **Which type to write.** `std::chrono::sys_time<std::chrono::microseconds>` for a struct that is a row or that travels between
  services. It is one type with every compiler, it reaches far beyond the year 9999, and a row reads back as it was written. It is filled
  with `std::chrono::floor<std::chrono::microseconds>(clock.now())`. `std::chrono::system_clock::time_point` stays a moment, and takes
  `clock.now()` as it is. Its unit is the compiler's choice, and with GCC it ends in 2262: there `9999-12-31`, the usual "never", is a
  fault. The header says both in one place, and the first example uses the type in microseconds.
- **The table hands a moment over as two numbers:** whole seconds since 1970, and 0 to 999,999,999 nanoseconds after them
  (`detail::moment_parts`). So no unit and no year is lost between a reader and a field. One number of nanoseconds would end in 2262.
  The header converts, and checks each step before it takes it.
- **The price.** Up to a microsecond is lost without a word, only where the type cannot hold it. The range still differs: the unit of
  `std::chrono::system_clock::time_point` is 100 nanoseconds with Visual Studio's library, nanoseconds with GCC's and microseconds with
  LLVM's. The check file asserts each of the three for the library that compiles it. And the recommended type does not take
  `clock.now()` without `floor`: the compiler stops there with GCC and with Visual Studio.
  - *Option A, the first version:* refuse what the type cannot hold. One rule for durations, rows and times. The table above is its price.
  - *Option B:* cut off everything below the unit of the field. No client is refused. A field in whole seconds then turns `10:15:30.999`
    into `10:15:30` without a word.
  - *Option C:* a type of our own with one fixed unit. Every platform agrees. It is a new public name, and `jumper::Clock::now()` gives a
    `std::chrono::system_clock::time_point` today.
  - *Option D, recommended after the review:* cut off only below the microsecond. The main session chose it on 2026-12-29, as a proposal, and the owner decided it on 2026-12-30.
- **A field is narrower than a value of a statement.** `SqlStatement::param` takes every `std::chrono::sys_time` that counts in whole
  numbers, also `std::chrono::sys_days` and one in minutes. This record does not change `sql.hpp` there. A field takes seconds and finer
  only, for the reason of section 2.

## 2. A date without a time

- **Is it needed now?** Not by the database probe, which needs a moment. PetClinic REST needs a birth date and a visit's date (D-38).
  D-69 keeps both as text with a cast in the statement.
- **Recommended:** not in 0.1, and refused by the compiler. A field that is a `std::chrono::sys_days`, a `std::chrono::year_month_day`, or
  any time point that counts days or longer does not compile. The sentence says to use a `std::string` that holds `2010-09-07`.
- **Why refuse, and not read a `sys_days` as a moment?** As a moment it would be written `"2010-09-07T00:00:00Z"`. A date is written
  `"2010-09-07"`. An agent that writes `sys_days birth_date` means the second. If the first compiled today, the second could never
  arrive without changing what programs send.
- **What it costs to add later.** One more `field_kind`, one text form, one `SqlValue::Kind` that every driver must learn (D-69, D-74),
  and one more type in each sentence. No program of a user changes, because no such field compiles today.

## 3. A time as text: in JSON, in a setting, in a query

One form for all three, stated once, at the top of `describe.hpp`: the date-time of RFC 3339, section 5.6 [R1].

- **Written.** In UTC, with `Z`, with seconds, and with 3, 6 or 9 digits of a second: as few as hold the value, and none for a whole
  second. `2026-12-29T10:15:30Z`, `2026-12-29T10:15:30.250Z`. This is what Spring Boot writes for an `Instant` by default (T-1, T-2), letter
  for letter. **Keep.**
- **Read.** With `Z` or with an offset, `+02:00`, and with 1 to 9 digits of a second. `t` and `z` count as `T` and `Z`, as the grammar
  of RFC 3339 allows.
- **Refused,** each with one fault that names the field:

  | Refused | Why | Spring |
  |---|---|---|
  | The empty text | It names no moment. `null`, or no member at all, says "no time" | Reads `""` and white space as null (T-6) |
  | No `Z` and no offset | The text names no moment | Refused too |
  | A time without its seconds, `10:15Z` | Not in the grammar of RFC 3339 | Refused too (T-2) |
  | An offset without its colon or its minutes, `+0200`, `+02` | Not in the grammar of RFC 3339 | Reads `+0000` and `+00` as `Z` (T-3) |
  | A second 60 | The system clock has no such second. Java reads it as 59 (T-2), and PostgreSQL as the next minute †: two readers disagree | Reads it as 59 |
  | An hour 24 | Not in the grammar | Reads `24:00:00` as the next day (T-2) |
  | More than 9 digits of a second | No type holds less than a nanosecond | Refuses a tenth digit too (T-2) |
  | A year that is not four digits, and a moment that in UTC lies outside the years 0000 to 9999 | RFC 3339 has four digits. So every moment that is read can be written | Writes and reads a longer year with a sign (T-2) |
  | A space for the `T`, white space around the text | Not in the grammar | Cuts white space off (T-3) |
  | A number, and digits in quotes | Nobody can tell seconds from milliseconds: Jackson counts a whole number in seconds (T-3), and Spring's own formatter counts it in milliseconds (T-4) | Reads both |
  | A moment that the type of the field cannot hold, but for digits below a microsecond, which are cut off | Section 1 | Cannot happen: an `Instant` holds nanoseconds |

- **On the way out, a moment outside the years 0000 to 9999 is written as `null`.** Visual Studio's `time_point` reaches beyond the
  year 30000.
  - *Option A, recommended:* `null`, as JSON already writes not-a-number and infinity (D-62). The output is always something that our own
    reader takes.
  - *Option B:* Java's form with a sign, `+30000-01-01T00:00:00Z` (T-2). It keeps the value. RFC 3339 has no such year, and our reader
    would refuse what our writer made.
  - *Option C:* throw. `to_json` throws for nothing else.
  *The price of A:* such a time leaves without a word. A program that uses `time_point::max()` for "never" sends `null`.
  - *Review: the price was understated.* By rule 4 of `json.hpp`, `null` reads back as the default of the struct. So "never" comes back as
    1970, with no fault unless the field is `required`: "never expires" becomes "expired". And `max()` lies beyond 9999 only with Visual
    Studio's and LLVM's library. With GCC's it is a text in 2262, so one program sends two different things. `json.hpp` now says both, and
    says what to write: a time that may be "never" is a `std::optional`, and "never" is the empty one. The map has a row for the difference.
- **A setting** reads the same text. A YAML file may write it with quotes or without: the builder reads the text as it stands, and never
  lets a YAML library make a time of it. Spring Boot does the same (T-5).
- **A query** reads the same text. `+` in a query is a space, so a client writes `Z`, or `%2B` for the `+` of an offset. `web.hpp` says so.
- **A database row.** A field that is a moment reads a column of the kind `timestamp`, and goes to a statement as one, exactly as a time
  point does as a value of its own (D-69). On the way in, what is below a microsecond is cut off. On the way out, a moment that the
  field's type cannot hold is `JUMPER-SQL-0002` with `range`. No kind of `jumper::SqlValue` is added, and no driver changes.
  - *Review: the cut has one direction.* A field hands its moment over as floored parts, and `param` hands over a raw count. A plain
    division would cut one nanosecond before 1970 to 0, and the parts cut it to -1 microsecond. `sql.hpp` now says at `sql_instant`: toward
    the past, also before 1970.
  - *Review: `infinity` in a time has a stated result.* A driver gives such a value the kind `other` (`driver.hpp`). `sql.hpp` now says that
    this is `JUMPER-SQL-0002` with `kind`, found at the row, also for a `std::optional`. It is never read as empty: "never" would turn
    into "not set".
- **The price of a strict reader.** A client that a Spring service accepted can get a 400: one that sends `1798539330`, or `+0000`. The
  answer names the field and the rule. D-62 has the argument: a strict reader can still become lenient, and not the other way round.

## 4. Bytes

- **The type is `std::vector<std::byte>`, and no other.** It is the type that `sql.hpp` takes for bytes.
- **A list of numbers and bytes are not mixed up.** A `std::vector<int>` is a list of numbers. A `std::vector` of `char`, of `signed char`, of
  `unsigned char` or of `char8_t` is neither, and does not compile as a field: `sql.hpp` refuses the first three as a value in the same
  words. *Review:* `char8_t` was a list of numbers in the first version.
- **Bytes of a fixed size** are the same type with `size(16, 16)`. A `std::array<std::byte, 16>`, a `std::span` and a
  `std::basic_string<std::byte>` are no field: the general sentence of `describe.hpp` now names the `std::vector` with its rule.
  **This takes something away.** In the signed header a `std::vector<unsigned char>` is a list of small numbers today, written `[222,173]`.
  `std::vector<std::uint8_t>` is the type that most C++ code uses for bytes. An agent that writes it would get a list of numbers, its own
  test would read it back, and the first real client would send Base64 and get a 400.
  - *Option A, recommended:* refuse it, with a sentence that names `std::vector<std::byte>`, and `std::vector<int>` for small numbers.
  - *Option B:* leave it a list of numbers. Nothing is taken away, and the trap stays.
  - *Option C:* make it bytes too. Two types for one thing, and `sql.hpp` says otherwise.
- **As text: Base64 by RFC 4648, section 4 [R2].** The letters, the digits, `+` and `/`, with `=` to fill the last group, and no line
  break. That is what Jackson writes by default (B-1). **Keep.**
- **Read: exactly what is written.** Each value has one text. Refused: white space, a line break, a last group without its `=`, the
  letters `-` and `_` of the other alphabet, a last group with bits set that belong to no byte, and a list of numbers.
  Jackson skips white space between groups, does not look at the spare bits, and reads a list of numbers too (B-2, B-3). **Change.**
  *The reason:* two texts for one value let a check of the text pass a changed text. RFC 4648, sections 3.3 and 3.5, name both risks.
  *The price:* a client that sends Base64 with line breaks, as some tools make it, gets a 400.
- **In a setting: yes.** A key is the use: `receipts.sealing-key`, marked `secret`. The same Base64. Spring has no Base64 there: it takes
  the bytes of the characters (B-4).
- **In a query: no.** `+`, `/` and `=` are the three letters that a query changes or needs escaped, and the other alphabet would be a
  second form. A struct in `jumper::Query` with bytes does not compile. A token in a query is a `std::string`.
  *What it costs to add later:* one more type in `detail::is_one_text`. No line of a user changes.

## 5. Which rules of a field hold?

| Rule or mark | A moment in time | Bytes |
|---|---|---|
| `required`, `secret`, `named`, `json_name`, a description | Yes | Yes |
| `not_empty`, `size(low, high)` | No | Yes: they count bytes, as `@Size` and `@NotEmpty` count an array (V-1) |
| `at_least`, `at_most`, `not_blank` | No | No |
| `bytes` | No | No: it marks a whole number that counts bytes, `10MB` |

- **A wrong rule is one sentence,** the one that `field` has today, with two more parts: what bytes take, and that a moment takes none.
  `field<&Picture::data>(bytes)` is the mistake to expect, so the sentence says that a `std::vector<std::byte>` needs no mark.
- **No rule for a moment in 0.1.** Bean Validation has `@Past` and `@Future` (V-2). They need the clock, and a reader has none today.
  The handler compares with `jumper::Clock`. *What it costs to add later:* two rules, a new `check_kind`, and a clock for each reader.
  **Not decided here:** whether the names `past` and `future` should exist only to give a sentence, as `min` and `max` do (AG-07). A fresh
  agent should show the need first.

## 6. What does a reader see that does not know a kind?

- **How `field_kind` is read today.** Nobody reads it yet: no module is built. The readers will be functions of the library, behind
  `detail::write_json`, `detail::bind`, `detail::sql_read_fields` and their like. No user and no driver sees the table.
- **Users build from source, at one version (D-13).** So a reader is never older than the header. Two cases are left:
  1. *A builder forgot the new kind.* The rule stands at `field_kind`: a reader names every kind in a `switch` without a `default`. GCC and
     Clang then stop the build, because warnings are errors. *Review:* Visual Studio has this warning, C4062, and it is off at the level
     of the build. The critic compiled both cases. `cmake/JumperToolchain.cmake` now makes it an error with `/we4062`, for our own code
     only. `driver.hpp` tells the author of a driver to write a `default`, which keeps this warning quiet there: the two rules do not clash.
  2. *A reader does not read a kind on purpose.* It refuses aloud, as its own header says, and never reads the field as another kind.
     `param_source` refuses a duration, a list and a struct with `JUMPER-SQL-0001`, and `query<T>()` refuses them
     when the file compiles (D-69). A query refuses a struct and
     bytes when the file compiles. JSON and settings read every kind.
- **A driver sees no new kind.** A moment travels as `SqlValue::Kind::timestamp` and bytes as `Kind::bytes`, which every driver must know
  from the start (D-69). `driver.hpp` does not change.
- **A new kind comes at the end** of the enum, and a new field of `detail::shape` at its end.

## 7. A field marked `secret`

Nothing new. The mark covers both kinds as it covers every kind (CFG-07): JSON writes `"******"`, and no fault, no log line and no dump
shows the time or the Base64. A struct that carries such a key to another service has a field without the mark (D-62). `"******"` is no
Base64, so what a struct with a secret wrote does not read back: that holds for a secret number today.

## 8. Wrong uses that get a sentence

| The mistake | The file in `examples/wrong` | The sentence begins |
|---|---|---|
| A `std::chrono::year_month_day` as a field | `field_that_is_a_date.cpp` | `jumper: a date without a time is no field in 0.1` |
| A `std::chrono::sys_days` as a field | `field_that_is_a_day_of_the_system_clock.cpp` | the same |
| A `std::chrono::steady_clock::time_point` as a field | `field_with_a_time_of_another_clock.cpp` | `jumper: this time is no moment that a field can hold` |
| A `std::vector<std::uint8_t>` for bytes | `field_of_bytes_as_small_numbers.cpp` | `jumper: bytes are a std::vector<std::byte>` |
| A `std::vector<char8_t>` for bytes | `field_of_bytes_as_char8_t.cpp` | the same |
| A `std::array<std::byte, 16>` for bytes of a fixed size | `field_of_bytes_with_a_fixed_size.cpp` | `jumper: this type has no field list`, which ends in: `Bytes of a fixed size are a std::vector<std::byte> with size(16, 16)` |
| The mark `bytes` on a `std::vector<std::byte>` | `bytes_mark_on_raw_bytes.cpp` | `jumper: this rule does not fit the type of the field` |
| A rule on a moment | `rule_on_a_moment_in_time.cpp` | the same |
| Bytes in a query | `route_query_with_bytes.cpp` | `jumper: a struct in jumper::Query has only fields that one text can fill` |
| `to_json` of a `std::vector<unsigned char>` | `to_json_with_bytes_as_small_numbers.cpp` | `jumper: to_json takes a struct with a field list` |

A time of the local zone, a time counted in fractions, a time in minutes and a time in 32 bits get the third sentence too. A
`std::time_t` is a whole number to the compiler, and nothing can tell it from one.

*Review.* The third sentence now says "in 64 bits". The sentence for a date also gives the cast for the way out, `birth_date::text`. A
`std::chrono::zoned_time`, a `std::tm`, a `std::chrono::year_month` and a map get the general sentence, which lists the types of a
field and now ends with two hints: bytes of a fixed size, and `get_sys_time()` for a `zoned_time`. A `zoned_time` has no wrong-use file:
not every standard library of the build has that type without a switch †.

## 9. What changes in a signed header

- **`describe.hpp`:** the sentence at the top that lists the types, and a block for the two kinds and their text. Two kinds at the end of
  `field_kind`, with the rule for readers. `moment_parts`, and two functions at the end of `shape`. `is_moment`, `is_bytes` and
  `why_no_field`. Three sentences in `field`, and two more parts in its sentence for a rule. Two branches in `make_shape`, and its last
  sentence. One clause each in the comments of `not_empty`, `size` and `field`. The include `<ratio>`. *Review:* the conversion is a
  function of its own, `moment_count`, so that a static assertion can call it.
- **`json.hpp`:** the two kinds in the lists of what is written and read, in `can_be_json`, in the sentences and comments of `to_json` and
  `from_json`, and the words `date_time` and `base64` for a fault. A repair: `std::byte` is an enum to the compiler, so
  `lists_an_enum` took bytes for an enum of the user.
- **`config.hpp`:** one item in the list at the top. **`web.hpp` and `detail/route.hpp`:** a moment in `detail::is_one_text`, the sentence
  of a query, and the comment of `jumper::Query`. **`sql.hpp`:** one sentence that said that a field list holds no time and no bytes.
  *Review:* and three comments, on the direction of the cut, on `infinity`, and on the times that `SqlRow::get` reads.
- **Not changed:** `driver.hpp`, `postgres.hpp`, `error.hpp`, and every line of code in `sql.hpp`.

## 10. What is weak, and what nobody checked

- **Nothing here was run against Spring.** Every fact below was read from code or documentation at a release tag. A judge case should
  compare the JSON of an `Instant` and of a `byte[]` with the original, letter for letter.
- **The first version passed all five checks of the repository:** GCC 14, GCC 15, Clang 21, Windows and the contracts. The version after
  the review was compiled with Visual Studio 2026 and with Clang 21 on Windows when this was written. GCC checks it after the push.
- **The range of `system_clock::time_point`** still differs by compiler: section 1. The header and the first example say what to write.
- **`null` for a year above 9999** loses a value without a word, and reads back as 1970: section 3.
- **The words `date_time` and `base64`** in a fault are a choice. They say what a client must send. *Review:* a fault of the settings uses
  the same two words as its `type`. The first version said `bytes` there, which is the word of the mark for `10MB`.
- **A fault does not say why a time was refused.** A text that is no time and a time that the type cannot hold both have `date_time`.
- **The rule for readers** now rests on a warning of all three compilers. A test of each reader with a struct of every kind is the
  second net, and the builder writes it.
- **No contract names these kinds.** Two lines that `03-contracts.md` could take: "A moment in time is JSON text in UTC by RFC 3339, as
  Spring writes an `Instant`" (S), and "A time without an offset and Base64 that is not canonical are faults that name the field" (J).

- **A newcomer wrote a service from the headers alone,** with a time, an empty time for "never", a date and bytes. It worked for JSON,
  settings and a statement, without help. Three sentences changed after that: the errors of `describe.hpp` name `std::chrono::sys_time<std::chrono::microseconds>`, the
  header says that the database is the first to check a date, and `SqlRow::get` names every time that it reads.
- **Closed since, and older than this record:** a struct with a list field compiled in `query<T>()` and threw there on every call (D-69). A
  sentence from the compiler looked possible. It changes `sql.hpp` in more than a comment, so it is not in this change. The owner allowed it on
  2026-12-30, issue #17 made it, and the owner signed it the same day.

## 11. The questions that the owner answered on 2026-12-30, each as recommended

1. **May a `std::vector<unsigned char>` stop being a field?** *Recommended:* yes. *The price:* a list of small numbers is a
   `std::vector<int>`, and a signed header takes something away.
2. **A time with more digits than its field holds: refuse it, or cut it off?** *Recommended after the review:* cut off what is below a
   microsecond, and refuse the rest. *The price:* up to a microsecond is lost without a word, where the type cannot hold it.
3. **A time above the year 9999 on its way out: `null`, Java's form, or a throw?** *Recommended:* `null`. *The price:* the value is
   gone, and it reads back as 1970. A time that may be "never" must be a `std::optional`.
4. **Is the strict reading right:** no number for a time, no second 60, no empty text, only the one Base64 text? *Recommended:* yes.
   *The price:* a client that Spring served can get a 400 that names the field. Spring reads `""` as null.
5. **Bytes in a setting, and none in a query?** *Recommended:* yes to both. *The price:* a token in a query is a `std::string`.
6. **No date and no rule for a time in 0.1?** *Recommended:* yes. *The price:* PetClinic's dates stay text, and a time is compared
   in the handler. A `std::string` also takes `2010-02-30`: the database refuses it with `JUMPER-SQL-0017`, and the handler turns that
   into a 400.

- **The cost if we are wrong.** Too strict: a sentence or a 400 that somebody did not expect, and one more type or form is an
  addition. Too loose cannot be taken back.
- **What would reopen it.** The thin slice, if nine digits or a line break arrive from a real client. PetClinic, for the date.
- **Rows for the map:** the twelve rows under D-83 in section 7 of `01-spring-map.md`.
- **Where it shows:** `libs/base/include/jumper/base/describe.hpp`, `examples/keep-a-time-and-bytes.cpp`,
  `examples/checks/moment_in_a_field.cpp`, and the ten files of section 8.

## Facts that were read

Spring Boot 4.2.1 pins Jackson 3.1.9 [S1]. Each fact was read at the link, on 2026-12-29. † marks a claim from memory.

| # | Fact | Ref |
|---|---|---|
| T-1 | Jackson 3 does not write a date as a number by default: `WRITE_DATES_AS_TIMESTAMPS` is off. An `Instant` is written with its own `toString()`. Spring Boot switches the feature off itself only where it is asked for the defaults of Jackson 2 | J1, J2, S2, S3 |
| T-2 | Java's form of an instant ends in `Z`, always has seconds, and has 0, 3, 6 or 9 digits of a second. On the way in it takes an offset, 0 to 9 digits, and letters in any case. It reads the second 60 as 59 and `24:00:00` as the next day. A year outside 0000 to 9999 has a sign | K1, K2 |
| T-3 | Jackson reads an `Instant` from a number with or without decimals and from a text. It cuts white space off the text. A text of digits is read as a number. A whole number counts seconds, because `READ_DATE_TIMESTAMPS_AS_NANOSECONDS` is on. `+0000`, `+00:00` and `+00` at the end become `Z` | J1, J3 |
| T-4 | Spring's formatter for an `Instant` first tries a whole number as milliseconds, then the form of an HTTP date for a text that begins with a letter, then Java's form. Spring Boot's binder of settings has it among its formatters | F1, F2, S4, S5 |
| T-5 | Spring Boot's YAML loader takes the rule away that makes a time of a text | S6 |
| T-6 | Jackson cuts white space off a text for an `Instant`. What is left empty is null by default: an empty text becomes null for a number, a boolean and a date or time, and the reader of a time is lenient unless it is told otherwise | J3, J8, J9 |
| T-7 | On Linux, Java's clock takes seconds and nanoseconds from `clock_gettime` | K3 |
| P-1 | PostgreSQL rounds the digits of a second in a text to microseconds | G1 |
| B-1 | Jackson writes a `byte[]` with its default variant of Base64: the alphabet with `+` and `/`, `=` as padding, and no line break | J4, J5 |
| B-2 | That variant needs the padding on the way in. The parser skips every character up to a space before a group of four. It shifts the spare bits of a last group away and does not look at them | J5, J6 |
| B-3 | Jackson reads a `byte[]` from a text, and also from a list of whole numbers | J7 |
| B-4 | Spring's editor for a `byte[]` takes the bytes of the characters of a text. It is a default editor, and Spring Boot's binder asks the editors first | F3, F4, S5 |
| V-1 | `@Size` and `@NotEmpty` take a text, a collection, a map and an array, and count the elements of an array | V1, V2 |
| V-2 | `@Past` takes an `Instant` among sixteen types, and asks a clock provider what now is | V3 |

- R1: <https://www.rfc-editor.org/rfc/rfc3339#section-5.6>
- R2: <https://www.rfc-editor.org/rfc/rfc4648#section-4>, with sections 3.3 and 3.5
- S1: <https://github.com/spring-projects/spring-boot/blob/v4.2.1/gradle.properties>
- S2: <https://docs.spring.io/spring-boot/how-to/spring-mvc.html#howto.spring-mvc.customize-jackson-jsonmapper>
- S3: <https://github.com/spring-projects/spring-boot/blob/v4.2.1/module/spring-boot-jackson/src/main/java/org/springframework/boot/jackson/autoconfigure/JacksonAutoConfiguration.java>
- S4: <https://github.com/spring-projects/spring-boot/blob/v4.2.1/core/spring-boot/src/main/java/org/springframework/boot/convert/ApplicationConversionService.java>
- S5: <https://github.com/spring-projects/spring-boot/blob/v4.2.1/core/spring-boot/src/main/java/org/springframework/boot/context/properties/bind/BindConverter.java>
- S6: <https://github.com/spring-projects/spring-boot/blob/v4.2.1/core/spring-boot/src/main/java/org/springframework/boot/env/OriginTrackedYamlLoader.java>
- J1: <https://github.com/FasterXML/jackson-databind/blob/jackson-databind-3.1.9/src/main/java/tools/jackson/databind/cfg/DateTimeFeature.java>
- J2: <https://github.com/FasterXML/jackson-databind/blob/jackson-databind-3.1.9/src/main/java/tools/jackson/databind/ext/javatime/ser/InstantSerializer.java>
- J3: <https://github.com/FasterXML/jackson-databind/blob/jackson-databind-3.1.9/src/main/java/tools/jackson/databind/ext/javatime/deser/InstantDeserializer.java>
- J4: <https://github.com/FasterXML/jackson-databind/blob/jackson-databind-3.1.9/src/main/java/tools/jackson/databind/ser/jdk/ByteArraySerializer.java>
- J5: <https://github.com/FasterXML/jackson-core/blob/jackson-core-3.1.9/src/main/java/tools/jackson/core/Base64Variants.java>, with `Base64Variant.java` beside it
- J6: <https://github.com/FasterXML/jackson-core/blob/jackson-core-3.1.9/src/main/java/tools/jackson/core/json/UTF8StreamJsonParser.java>
- J7: <https://github.com/FasterXML/jackson-databind/blob/jackson-databind-3.1.9/src/main/java/tools/jackson/databind/deser/jdk/PrimitiveArrayDeserializers.java>
- J8: <https://github.com/FasterXML/jackson-databind/blob/jackson-databind-3.1.9/src/main/java/tools/jackson/databind/cfg/CoercionConfigs.java>
- J9: <https://github.com/FasterXML/jackson-databind/blob/jackson-databind-3.1.9/src/main/java/tools/jackson/databind/ext/javatime/deser/JSR310DeserializerBase.java>
- F1: <https://github.com/spring-projects/spring-framework/blob/v7.1.1/spring-context/src/main/java/org/springframework/format/datetime/standard/InstantFormatter.java>
- F2: <https://github.com/spring-projects/spring-framework/blob/v7.1.1/spring-context/src/main/java/org/springframework/format/datetime/standard/DateTimeFormatterRegistrar.java>
- F3: <https://github.com/spring-projects/spring-framework/blob/v7.1.1/spring-beans/src/main/java/org/springframework/beans/propertyeditors/ByteArrayPropertyEditor.java>
- F4: <https://github.com/spring-projects/spring-framework/blob/v7.1.1/spring-beans/src/main/java/org/springframework/beans/PropertyEditorRegistrySupport.java>
- K1: <https://docs.oracle.com/en/java/javase/25/docs/api/java.base/java/time/format/DateTimeFormatter.html#ISO_INSTANT>
- K2: <https://github.com/openjdk/jdk/blob/jdk-25-ga/src/java.base/share/classes/java/time/format/DateTimeFormatterBuilder.java>
- K3: <https://github.com/openjdk/jdk/blob/jdk-25-ga/src/hotspot/os/posix/os_posix.cpp>, `javaTimeSystemUTC`
- G1: <https://github.com/postgres/postgres/blob/REL_18_1/src/backend/utils/adt/datetime.c>, `ParseFractionalSecond`
- V1: <https://github.com/jakartaee/validation/blob/3.1.1/src/main/java/jakarta/validation/constraints/Size.java>
- V2: <https://github.com/jakartaee/validation/blob/3.1.1/src/main/java/jakarta/validation/constraints/NotEmpty.java>
- V3: <https://github.com/jakartaee/validation/blob/3.1.1/src/main/java/jakarta/validation/constraints/Past.java>
