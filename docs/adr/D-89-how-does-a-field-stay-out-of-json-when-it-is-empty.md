# D-89. How does a field stay out of JSON when it is empty?

Proposed 2027-01-02 by the designer of issue #26. Nothing here is decided: only the owner closes it, and the two headers that it changes are signed (D-09).
This is row 1 of `docs/releases/0.1/thin-slice.md`, section 2.

- **The question.** The reference service leaves a field out of an answer when it is null, or a text or a list that is empty
  (`bench/README.md`, section 1). The writer always writes `null`, `""` and `[]`. So the slice has a struct for each of the four forms of a
  fruit, and builds a text for each fruit.
- **The proposal.** A mark for a field, beside `secret`, `required` and `bytes`:

      field<&Fruit::description>(omit_empty)

  The JSON writer leaves the field out, with its name, when it is an empty `std::optional`, an empty `std::string` or an empty `std::vector`.
  The example is `examples/leave-an-empty-field-out.cpp`.

## 1. Beside Jackson

Spring writes JSON with Jackson, and Jackson has `@JsonInclude(JsonInclude.Include.NON_EMPTY)`. Its own text says what it leaves out: null, an
absent `Optional`, a collection and a map that are empty, and an array and a text of length zero
(<https://github.com/FasterXML/jackson-annotations/blob/2.x/src/main/java/com/fasterxml/jackson/annotation/JsonInclude.java>, read on 2027-01-02).

| The field | Jackson with `NON_EMPTY` | `omit_empty` |
|---|---|---|
| null, or an `Optional` without a value | Left out | Left out: an empty `std::optional` |
| An empty text | Left out | Left out |
| An empty list | Left out | Left out. Bytes too: a `std::vector<std::byte>` without a byte |
| An `Optional` that holds an empty text | Written † | Written: it holds something |
| A number 0, and `false` | Written | **Does not compile.** The sentence says that a number is always written, and to use a `std::optional` |
| The mark on a class, for all its fields | Allowed | Not in 0.1 |
| One setting for every field of the program, `spring.jackson.default-property-inclusion` † | Allowed | Not in 0.1 |
| `NON_NULL`, `NON_ABSENT`, `NON_DEFAULT` | Allowed | Not in 0.1 |

The row with † is read from Jackson's source and not run: `ReferenceTypeSerializer.isEmpty` asks the held value only when a second setting,
the one for the content, says so.

## 2. The choices

| The choice | Why | The other way, and its price |
|---|---|---|
| The name `omit_empty` | It says what happens, as `secret` and `required` do. Go writes `omitempty`, so an agent's first guess is one underscore away | `non_empty`, Jackson's word: it reads like the rule `not_empty`, which refuses an empty value. `skip_empty`: `skip<>` already means "not in the list" |
| A mark for one field | The field list is where a reader looks for what JSON does with a field | A mark for a struct or a setting for all: a field then leaves an answer and nothing at the field says so |
| One mark, and no `omit_null` beside it | The row asks for one. A field that must stay as `""` has no mark | Two marks: an agent has to choose, and the reference service needs only this one |
| A number, a bool, a time and a struct do not compile with it | None of them can be empty. Go's `omitempty` drops a 0, and a price of 0 then vanishes. The compiler answers that guess | Let it compile and do nothing, as Jackson does: a mark that lies |
| `omit_empty` beside `required` does not compile | What the writer leaves out, the reader then refuses. No text of such a struct reads back | Allow it: a struct that is only written could want both. Nobody asked |
| A `secret` field is always written, as `"******"` | That is today's rule. With the mark, a reader of the text could tell an empty secret from a set one | Leave it out when empty: it tells whether a secret is set |
| The mark looks at its own field only | A struct inside has its own list and its own marks | Leave out a struct whose fields are all left out: then `{}` and "no member" mean the same, and the writer must look ahead |
| Only the JSON writer uses it | Settings and SQL write no member | A prefix, `json_omit_empty`, as `json_name` has: longer, and no second reader is in sight that it must be told from |

## 3. How it reads back

Reading does not look at the mark. A member that is absent keeps the default of the struct, by rule 4 of `json.hpp`, which is signed.

- A field whose default is empty reads back as it was.
- **A field whose default is not empty does not.** `std::vector<std::string> tags{"new"}` with the mark: an empty list is left out, and the reader
  gives the default, `{"new"}`. The header says so, and the example shows it as its failure. The compiler does not catch it: it would have to
  build the struct at compile time, and a struct need not allow that.
- An empty `std::optional<std::string>` and one that holds `""` stay two things: the first is left out, and the second is written.

## 4. The exact words

| # | Header | The words now | The exact words | The reason | The price |
|---|---|---|---|---|---|
| 1 | `describe.hpp`, a new mark after `bytes` | | "The JSON writer leaves the field out, with its name, when it is empty: a std::optional without a value, a std::string without a character, a std::vector without an item. Jackson calls this `NON_EMPTY`. Only the JSON writer uses it, and <jumper/json/json.hpp> says how such a field reads back. It is for a field that can be empty. A number, a bool, a time and a struct are always written, and the mark does not compile there. It does not compile beside `required`." | Row 1 | One more word in a field list |
| 2 | `describe.hpp`, at `field`, and in the sentence of the compiler for an unknown option | "`json_name{...}`, `secret`, `required`, `bytes`, and rules" | "`json_name{...}`, `secret`, `required`, `bytes`, `omit_empty`, and rules" | The two lists of what may follow a field | None |
| 3 | `describe.hpp`, two sentences of the compiler, new, each with a file in `examples/wrong` | | "jumper: omit_empty is for a field that can be empty: a std::string, a std::vector or a std::optional. A number, a bool, a time and a struct are always written. To leave one out, make the field a std::optional" | AG-06 | None |
| | | | "jumper: a field is required or omit_empty, and never both: what the writer leaves out, the reader then refuses" | | |
| 4 | `json.hpp`, "What is written", a new line | | "A field marked `omit_empty` is left out, with its name, when it is an empty std::optional, an empty std::string or an empty std::vector, bytes too. A std::optional that holds an empty text or an empty list is written: it holds something. The mark looks at its own field, and not at the fields of a struct inside. A field that is also marked `secret` is always written, as `"******"`. The outermost value is always written. Reading does not look at the mark: by rule 4 below, the absent member keeps the default of the struct. So the field reads back as it was when that default is empty, and as the default when it is not." | Row 1 | Section 3 |

In `namespace detail` of `describe.hpp`, the tables of a field list get one more flag, at the end, and the mark of a list counts it. So two files with two lists for one struct, one with the mark
and one without, are found at the start as before (JUMPER-BASE-0003).

## 5. Not built yet

The writer of the slice does not read the mark: it writes `null`, `""` and `[]` for a marked field. The reference service still has its four
structs. Until the writer is built, the example's own checks would fail: the examples are type-checked and do not run.

## 6. The rest

- **Contracts.** WEB-04 and WEB-11 are about reading, and do not change. No contract names what is written.
- **The cost if we are wrong.** The mark is an addition. A second mark, or a setting for all fields, can follow without a change to this one.
- **What would reopen it.** A judge case in which the Spring original leaves out a null and keeps an empty list: that is `NON_NULL`.
- **Rows for the map.** Section 7 of `01-spring-map.md`: three rows.
- **Where it shows.** `libs/base/include/jumper/base/describe.hpp`, `libs/json/include/jumper/json/json.hpp`,
  `examples/leave-an-empty-field-out.cpp`, and two files in `examples/wrong`.
