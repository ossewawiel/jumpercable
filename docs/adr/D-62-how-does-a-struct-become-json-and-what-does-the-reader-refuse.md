# D-62. How does a struct become JSON, and what does the reader refuse?

Proposed 2026-12-28 by the designer of issue #14, stage 2. Changed in round 2 the same day, after a critic and a newcomer tested the headers. Changed in round 3, after their second reports. Closed in part on 2026-12-29:
only the points directly under the owner's answer. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-29:** "Yes to all seven design questions as you recommend them", and the signature of the headers.

- `\u0000` in a JSON text is refused.

The rest of this record is the proposal. Only the points above are decided.

- **The proposal.** Two functions and one class, all through the field list of D-38:

  ```cpp
  std::string text = jumper::to_json(order);
  jumper::Result<shop::Order> order = jumper::from_json<shop::Order>(text);   // every wrong field, or the order
  jumper::Result<jumper::Json> any = jumper::Json::parse(text);               // a value to read, for a free form
  ```

- **How it works.** `detail::shape_of<T>()` gives the table of the field list, and one function in the library walks it, with the JSON engine
  behind our own source file (D-16, P-08). Trial 1 measured this form on the four compilers. No type of an engine is in the header.
  The mark of the list is worked out in the caller's file, as `Config::bind` does, so two lists for one struct are found (D-38).
- **Reading returns a `jumper::Result`.** A wrong text is the common case of a server, and a throw costs 6 to 9 µs (TL-15). The error holds
  one fault for each field, with `field` and `rule` as details, so a handler turns it into a problem with one call (D-60).
- **The reader is strict where a second reader could disagree.** Two parsers that read one text differently are how a check in a gateway
  is passed by. So the reader takes RFC 8259 and nothing more: no comment, no single quote, no trailing comma, no `NaN`, no byte order mark,
  no lone surrogate, no second value. A member that comes twice gives the last value, as Jackson does by default.
- **The lines that decide the safety of the reader** (the owner signs them, D-09), all at the top of `json.hpp`:
  1. Rule 1: what is JSON, and what is refused.
  2. Rule 2 and `JsonLimits::nesting`: 1000, and one more is refused. The reader must not use the call stack for nesting without this
     limit, and the test nests 1001 deep. Jackson's default is 1000 too.
  3. Rule 3: a member is matched by its exact name, an unknown one is skipped and must still be JSON, and the last of two counts.
  4. Rule 5: what is converted. A number that does not fit its type is a fault and never wraps.
  5. Rule 7: a fault never holds the value, nor a part of the text.
  6. Rule 1, the last sentence: `\u0000` is refused, though RFC 8259 allows it. A NUL in a text cuts it short in every C interface
     behind the handler, and a database refuses it later with a worse message.
  7. Rule 6: the reader stops after 100 faults. A body of 1 MB can hold 60,000 wrong fields, and each would be an entry of the answer.
  There is no limit on the size of the text here: the server limits the body (D-64, L2), and a caller with a text from elsewhere limits it
  before the call. There is no limit on the number of members: an unknown member costs its length and no memory, and a known one is a field.
- **Round 2: four sentences that were missing.** A name is compared after its escapes are read, as RFC 8259, 8.3 says: `"\u0069d"` is
  `id`, and that decides what comes twice. The rules of the list are checked for a field that kept its default, as Bean Validation checks
  the object after binding: an absent `customer` with `not_blank` is a fault. A fault of the outermost value has a `rule` and no `field`.
  `Json::as_bool()` in an `if` is true for `false`, and the comment says what to write.
- **Round 3: two fields with one name in JSON do not compile.** `named{"event_id"}` on one field beside a field `event_id` wrote one name
  twice, and the reader filled only one of the two fields. Nothing said so. `json.hpp` now spells the names while the file compiles, and
  refuses the struct where it is read or written: in `to_json`, in `from_json`, and as a body, a query or an answer of a route. It walks
  into the structs inside. The spelling is one function, `detail::json_speller`, which the writer and the reader use too: each `_` is
  dropped, and a small letter after it becomes a capital, but not at the start of the name. `examples/wrong/json_two_names_alike.cpp`.
- **The refusal of `\u0000` moves a judge case.** `events-database-refuses` posts an employee id with `\u0000`. Spring passes it on, the
  database refuses it, and the answer is 500. Here the reader refuses the text: 400. The rule stays, because a NUL cuts a text short in
  every C interface behind the service. The owner agreed on 2026-12-29 (D-66, section 4).
- **An enum field gets a sentence of our own.** The signed `describe.hpp` answers an enum field with a list of the kinds that a field may
  be. It names neither the enum nor what to write. `to_json`, `from_json` and the routes ask first, for the fields of the struct itself,
  and say: make the field a `std::string`. A struct deeper inside still gets the signed sentence. D-66, need 2, is the real repair.
- **For the builder.** The members of a `jumper::Json` object are kept in the order of the text and found by comparing names: no hash
  table that a stranger can fill with colliding names. Nesting of 1000 must fit the smallest stack of the library's own threads, or the
  reader keeps a stack of its own: the test runs on that thread.
- **What is converted, and why.** A text field also reads a number or a `bool`, as its text: the first judge posts `"name": 42` and Spring
  stores `"42"`. Nothing else is converted. Jackson also reads `"5"` into an `int` and `1.0` into one. Here both are faults, because a
  client that sends a text for a number has a bug that the 400 shows. †
- **`null` and absent are one case** for a field: it keeps the default of the struct, unless the list says `required` (D-38 has the row).
- **`jumper::Json` is in 0.1, read-only.** The first judge has a route whose body is a list of anything, and each item gets a verdict:
  "event must be a JSON object". No struct fits a body that may be wrong in every item. The class has `kind`, `size`, two `operator[]` and
  three readers that return `std::optional`. A missing member reads as `null`, so no call throws and no chain of `[]` needs a check.
  Writing through it, and walking the members of an object, are left out (D-66).
- **What is written.** The shortest form of a `double` that reads back, always with a fraction (the judge expects `0.0` and `9.0003`).
  Not-a-number and infinity become `null`, because JSON has no word for them. A `secret` field becomes `"******"`, so a struct of settings
  cannot leak a key through an endpoint. A byte that is no UTF-8 becomes U+FFFD, so the output is always JSON.
- **A large body on an event loop.** Reading 1 MB takes about 3 ms (trial 1: 3.3 µs for 1 KB), under the 100 ms after which a blocked loop
  is logged. A plain handler reads on its own thread. A program that raises the body limit far above that for an awaiting handler will see
  the log line with the name of the route (CTX-06).
- **The cost if we are wrong.** A stricter reader refuses a client that a Spring service accepted. The 400 names the field and the rule, so
  the client can be repaired. A reader that is too lenient cannot be made strict later without breaking clients, so strict is the side that
  can still move.
- **What would reopen it.** A second judge whose clients send texts for numbers. A measurement that shows the walk of the table too slow
  against the targets of the thin slice.
- **Decided with D-66, section 4:** the refusal of `\u0000`. The three points below are proposals.
- **Decided here as a proposal, with no question.**
  1. *Does the last of two members count, or is a member that comes twice refused?* The proposal follows Spring, which the first judge
     measured. A gateway that checks the first copy is passed by with the second: that is the case for a refusal. *Recommended:* follow
     Spring for 0.1, and say so in rule 3. *The cost if wrong:* a refusal later breaks clients that send a member twice, which are
     faulty clients. A refusal now makes one judge case differ.
  2. *Is "no text for a number" acceptable, against Jackson's default?* *Recommended:* yes. *The cost if wrong:* a ported service refuses
     requests that the original took, and the fix is a flag on the field list, which is an addition to a signed header.
  3. *Is a read-only `jumper::Json` enough for 0.1?* *Recommended:* yes. *The cost if wrong:* a handler that must answer with a free form
     builds its text by hand, and a writing form is an addition.
- **Rows for the map:** `ObjectMapper`, `FAIL_ON_UNKNOWN_PROPERTIES`, coercion of scalars, `JsonNode`, `@JsonProperty`, the nesting limit.
- **Where it shows:** `libs/json/include/jumper/json/json.hpp`, `examples/read-and-write-json.cpp`, `examples/wrong/to_json_without_a_list.cpp`,
  `examples/wrong/from_json_without_a_list.cpp`, `examples/sketches/web.cpp` sketches 4 and 8.
