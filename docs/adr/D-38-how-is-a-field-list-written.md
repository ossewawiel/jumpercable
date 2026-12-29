# D-38. How is a field list written: names, rules, and two lists for one struct?

Proposed 2026-12-27 by the designer of issue #13, and changed on 2026-12-27 after each of three reviews. Closed in part on 2026-12-28: only the points directly under the owner's answer. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-28:** "Ja vir al sewe, en ek teken" (yes to all seven, and I sign).

- Two different field lists for one struct are found at the start and not in the build. The sentence in `02-architecture.md` has changed.

D-04 chose field lists. The descriptions trial left four points open. This record answers them.

- **One rule for names.** The name of a field is its C++ name, in `snake_case`. Each reader spells it in its own way: `time_to_pay` is `time-to-pay` in
  settings, `timeToPay` in JSON and `time_to_pay` in SQL. `named{"..."}` replaces the C++ name before that step.
  *The reason:* each of the three worlds has a habit, and a user of Spring finds the habit that Spring and Jackson show them.
  *The cost if we are wrong:* a house that writes `snake_case` JSON adds `named` to every field, or we add one switch for the whole reader later. That
  switch is an addition.
- **The rules are `at_least` and `at_most`, not `min` and `max`.** `<windows.h>` defines `min` and `max` as macros, so `jumper::min(1)` does not
  compile in a file that includes it. A user of Bean Validation writes `min` first, so `(jumper::min)(1)` exists and fails with the sentence "write
  at_least(1)". The other rules keep the names in common use: `not_empty`, `not_blank`, `size(low, high)`. Ours are `required`, `secret`, `bytes`.
- **A bound with a fraction is a rule of its own.** `at_least(0.5)` keeps the 0.5, and it fits only a `float` or a `double`. On a whole number it does
  not compile. The first design cut it to 0 without a word.
- **A rule on an optional field applies to the value when there is one.** The trial could not write this, and its meaning is clear.
- **`required` says that some source must give the value.** Without it, a field that nobody sets keeps the default of the struct. For settings, the
  start fails with `JUMPER-CFG-0004`. For a JSON body, the reader refuses the body.
- **A secret is a property of the field,** and it covers everything inside the field. No fault and no JSON output shows its value (CFG-07).
- **Two lists for one struct are found when the program starts.** The linker keeps one of two different lists without a word. So each file computes
  a number from the lists that it sees, and each call that binds a struct passes that number. Each table that the program really has holds the number
  of its own list, and the library works out the same number again from those tables. When the two differ, the start fails with `JUMPER-BASE-0003`,
  and the fault names the struct. The number covers the lists inside a list: of a nested struct, and of the struct in a `std::vector` or a
  `std::optional`.
  - **A struct that holds itself has a number too:** `struct Node { std::string name; std::vector<Node> children; };`. The walk ends at a struct that
    it is already inside. The same holds for two structs that hold each other. The second design never ended there, so such a struct did not bind.
  - **The first two designs kept no number in the table.** A struct that was bound once then had nothing to be compared with.
  - **The library must repeat the walk of the header exactly.** The rule is written beside `detail::marks` in `describe.hpp`. A test of jumper-base
    must compare the two for a nested struct, for a struct that holds itself, and for two structs that hold each other.
  *This is weaker than a failed build, which `02-architecture.md` asked for before.* C++20 has no way to fail the build here.
  **`02-architecture.md` now says:** "A struct is described once, in one
  header beside it. Two different descriptions of one struct stop the start with `JUMPER-BASE-0003`."
  *The cost if we are wrong:* a list that differs only in a description has another number, so the check is strict. Two files with the same list in
  two places pass, which is harmless. A struct that is described and never bound, as a JSON body will be, is checked by the reader that takes it: job
  #14 must pass the number in the same way.
- **Not in 0.1:** enums, maps, dates, exact decimals, a `pattern` rule, and a struct with a base class. PetClinic REST needs a date (a pet's birth
  date and a visit's date) and a pattern (an owner's telephone). Each is a new kind of field or a new rule, and none is a new concept. Job #14 must
  choose the dialect of the pattern.
- **Rows for the map:** `@Min` and `@Max`, and `@NotNull`. They are in section 7 of `01-spring-map.md`.
- **Where it shows:** `libs/base/include/jumper/base/describe.hpp`, `examples/bind-settings.cpp`, `examples/wrong/forgotten_field.cpp`,
  `examples/wrong/fraction_on_a_whole_number.cpp`, and sketches 12 and 13 in `examples/sketches/config.cpp`.
