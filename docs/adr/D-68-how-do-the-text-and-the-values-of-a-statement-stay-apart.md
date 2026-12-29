# D-68. How do the text and the values of a statement stay apart?

Proposed 2026-12-29 by the designer of issue #1, stage 1. Changed the same day, after a newcomer wrote a program from the headers alone.
Changed again the same day, after a critic, two newcomers and a fact checker tried the headers: the changes carry the word *Review*.
The facts behind them are in `docs/research/08-data-access-facts.md`, cited here as 08 with the number of a row.
Closed in part on 2026-12-29: only the points directly under the owner's answer. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-29:** "Yes to all the questions", to eight questions with a recommendation each, and to the signature of the headers of jumper-sql.

- A `param` that the text does not name is a fault.

The rest of this record is the proposal. Only the points above are decided.

DATA-01 says: the SQL text and the values travel apart, and no call joins a value into SQL. D-08 adds a small safe helper for a filter that is
not always there.

- **The proposal.** `jumper::Sql` is the text of a statement, and it is made from text in quotes only. Its constructor runs while the file
  compiles, so it takes a string literal and nothing that exists only when the program runs. `sql(...)` takes a `jumper::Sql`. A
  `std::string`, a `const char*` and a `std::string_view` do not compile, and the sentence says to write `:name` and `param`.
  The constructor reads every character of its text. So an array that the program can still change is refused too: the newcomer got a
  `static char made[128]` through the first version, which only took the address.
  *What it does not stop:* a text that a build step writes into a header before the compiler runs. That is code, like every other line.
  *Review, not repaired:* on Visual Studio alone, a `mutable` array inside a `constexpr` struct gets text of the running program through.
  Clang and GCC refuse it. Nobody writes it by accident, and the header cannot see it, so this is a note for a reviewer.
  *Review:* a pointer gets a sentence of its own: "a constant with SQL is declared `jumper::Sql`, and not `auto` or `const char*`".
- **Why the compiler, and not a rule in a document.** DATA-01 is judged by reading. A rule that a reader must check in every call is
  broken once. With this type, every statement of a program is a literal in its source: a reader, and the check of D-08 in 0.2, find them
  all with a search for `sql(` and `jumper::Sql`.
- **The helper for a filter.** Texts in quotes can be joined with `+`, and `jumper::Sql::when(condition, " and city = :city")` is the part, on or
  off. The value is given in every case, and the value of a part that is off is not sent. So the caller writes no `if` around `param`
  (AG-03). `SummaryEventRepository` of timewarp has such a filter at the end of one statement and inside a subquery of another: sketch 4
  has both.
- **Review: a filter that was forgotten is a fault.** The first version sent no value whose name the text did not hold, as Spring does
  (08, S-5). So `db.sql("select id from orders").param("tenant", tenant)` compiled, ran, and returned the rows of every tenant. Now a
  `jumper::Sql` keeps the parts that `when` switched off, and a `param` whose name stands in no part, on or off, throws `JUMPER-SQL-0001`
  with `what` as `value_unused`, before anything is sent. `param_source` stays lenient: an object has fields that a statement does not use.
  *Why now:* a fault that is added later breaks programs that run. *The cost:* a `param` that is left over after a change of the text
  stops the call, where Spring says nothing. It is a row of the map.
  - *Not chosen: a mark inside the SQL,* such as `[[ and city = :city ]]`, that the library drops when the value is empty. The caller writes
    even less. But the text is then no SQL any more, a tool for SQL cannot read it, and "empty" would mean two things: no filter, and
    `is null`.
  - *Needs no helper at all:* `where (:city is null or city = :city)`. It works, because a null has a type here (D-69). It is the form for a
    statement that is one named constant.
- **No way in for text that was made while the program runs.** There is no `Sql::from(std::string)`. *What a user does:* an order that the
  request chooses is a `switch` over texts in quotes. A table whose name comes from a setting cannot be written in 0.1.
  *The cost if we are wrong:* the first user with such a table is stuck, and reaches into `jumper::detail`. *To add it later:* one static
  function with a name that a reviewer cannot miss. It is an addition. jumper-migrate runs the text of a file through a function of the
  library that no user's header shows.
- **SQL in files is not in 0.1.** D-08 allows files or named constants. A statement is a named constant, `inline constexpr jumper::Sql`, in a
  header, as a raw string where it is long. *To add files later:* a function that reads a file at the start, so that `jumper check` finds
  a missing one. That needs a list of the files, which nothing here blocks.
- **A text of at most 16 parts.** `jumper::Sql` holds views of its parts, and no memory of its own. So it is a constant when its parts
  are, a copy is cheap, and an awaiting function takes it by value. One part more throws `JUMPER-SQL-0001`, or stops the compiler when the
  text is a constant. *The cost:* a statement with more than fifteen optional parts needs two steps.
- **Names.** A name is a colon and a C++ name. `::` is a cast. A colon before anything else is left alone, and nothing in quotes or in a
  comment is a name. The library finds the names and gives the driver its own markers: `$1` or `?` (D-72). *The one trap:* `list[low:high]`
  with two column names. The sentence of the fault for a missing value says to put a space after the colon.
  *Review:* the database's own marker outside quotes is refused, with `what` as `text`: `a = $1 and b = :b` gave both places the value of
  `:b`. So is a comment that the database would run as code, which MariaDB has. And the header says that a name stands only where a value
  can stand: `order by :column` sorts by a constant, and PostgreSQL gives no error for it (08, section 5).
- **Only names, no `?`.** Spring takes both. One way is enough (AG-02), a name is checked, and a position is not.
- **A name without a value is a fault before anything is sent.** Spring throws for it too, unless no value at all was given: then the
  text goes to the database with its names in it (08, S-5). A second `param` with one name replaces the first, as in Spring †.
- **A list.** A `std::vector` of values becomes `?, ?, ?` for `in (:ids)`, as in Spring. An empty one throws `JUMPER-SQL-0001`: Spring sends
  `in ()`, and the database refuses it (08, S-4). A list stands only inside `in (...)`: `= any(:ids)` wants an array, which is no value here.
  The fault comes when the statement runs, and only when the text that is sent holds the name. *Why:* the filter that everybody writes
  is `Sql::when(!ids.empty(), " and id in (:ids)")` with `.param("ids", ids)`, and the value is given in every case. A fault at `param`
  would refuse exactly that. A text with a zero byte follows the same rule.
- **The cost if we are wrong.** A program that builds SQL from a configuration, such as a report tool, cannot use this client.
- **What would reopen it.** The port in 0.3, if it has statements that are built at run time. The typed builder of D-08, which would be
  the better answer for those.
- **Rows for the map:** text from a `String`; `?` beside names; an empty list; a value whose name the text does not hold.
- **Where it shows:** `jumper::Sql` in `<jumper/sql/sql.hpp>`, `examples/wrong/sql_from_a_string.cpp` and `sql_joined_with_a_value.cpp`.
