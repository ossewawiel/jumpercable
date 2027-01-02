# D-88. How does a starter check its settings before anything is built?

Proposed 2027-01-02 by the designer of issue #26.
Closed 2027-01-02.

**The owner's answer, 2027-01-02:** "Yes merge it", to the question whether the owner signs all four parts of the header changes, with the new contract WEB-12, so that
pull request #28 can merge. Each part had a recommendation, its price, what speaks against it and the exact words.

- A starter checks its settings with `starter.check`, in the words of section 4.
- What is not built comes back to the owner when the build or the second measurement shows that it is wrong.

Where the text below says "proposal" or "recommended", that is what the owner decided. A claim with † is still from memory: check it before
somebody builds on it.

This is row 14 of `docs/releases/0.1/thin-slice.md`, section 2.

- **The question.** Five signed headers promise that `--jumper-check` finds a fault in the settings of a starter without building a component:
  JUMPER-SQL-0016 in `sql.hpp` and `postgres.hpp`, JUMPER-OPS-0001 in `ops.hpp`, JUMPER-TELEMETRY-0001 in `telemetry.hpp` ("a value that 0.1
  cannot follow stops the start"), and the folders and file names of `migrate.hpp`. CLI-02 is the contract behind them. The last one needs
  the disk: a folder that is not there is such a fault. A starter can list components and settings. It has no place for a check.
- **What the slice does.** The check runs in a start function. So its faults come at the start only, below a fault JUMPER-APP-0002, "a start
  function threw", and `--jumper-check` finds none of them.
- **The proposal.** One line in the function of a starter:

      starter.check(jumper::deps<MailSettings>{}, [](const MailSettings& mail) { return mail_faults(mail); });

  The function gets bound settings and gives faults. It runs when the settings are bound and before any component is built: at the start, in
  `--jumper-check`, and in `Application::check()`. The example is `examples/check-the-settings-of-a-starter.cpp`.

## 1. The options

| | What a check gets | Its price |
|---|---|---|
| A | No check. A start function does it, as in the slice | Five signed headers promise what no starter can do |
| **B, recommended** | Settings structs, named in `jumper::deps`, each bound and checked by its field list | A check reaches only what a struct holds. See section 3 |
| C | The whole `jumper::Config`, to read a key by its name | `Config::get` is refused on purpose: a key by its name has no type, no rule and no place in the schema. A check would also not know which value is a secret |
| D | Components too | Then `--jumper-check` builds something, and CLI-02 says that it opens no port and no connection |

## 2. The smaller choices

| The choice | Why | The other way, and its price |
|---|---|---|
| The function is a lambda that captures nothing | The library keeps no object of the starter. A making function has the same rule, with the same sentence of the compiler | A function pointer: the library would keep it. The lambda may call a named function, so a test can call that one alone, as the example does |
| Only settings in `jumper::deps`. A component there does not compile | Nothing is built when the check runs | Option D |
| For one struct, the faults of its field list come first. A check that takes such a struct does not run, and the checks of other structs still run | A check never reads a struct that is half bound. A key under its prefix that nothing in the program knows counts as such a fault (CFG-04): a condition can know a key that the struct does not have, and such a key is no fault. CTR-05 allows a fault that shows after the first repair. The first form said "first and alone", which was false beside the sentence that the other checks still run | Run it anyway: a check would judge a default that the operator did not mean |
| A struct that a check lists and nobody binds: JUMPER-CTR-0001 | The same fault as for a constructor that takes it, with the line of the check | Bind it in silence, under no prefix: the check would read defaults only |
| A check of settings that only a default uses takes `.when(jumper::present<C>())` | A default steps aside when a test or an application brings its own. A default that stepped aside is not present, so the check does not run in a test that replaces the default. The struct is still bound there, and the rules of its field list still hold. It needs a class C that only the default gives: beside `add_default<C>()` a replacement gives a C too, and the check still runs, so the starter writes `add_default<I, C>` | The library ties a check to a component by itself: it cannot know which component reads which struct |
| It opens no port and no connection, and changes nothing. It may look at a file or a folder that a setting names | `migrate.hpp` promises that `--jumper-check` finds a folder that is not there. CLI-02 forbids a port and a connection, and not the disk | "No file": the promise of `migrate.hpp` would stay open |
| An exception that leaves the function is one fault, JUMPER-CTR-0009, and the other checks still run. The fault has the starter and the line, and not the text of the exception | A check builds texts, so it can throw. One broken check must not hide the faults of the others. The text of an exception can hold a value of a secret field, and CFG-07 says that no fault prints one | `noexcept` by force: a check that runs out of memory would end the process. Or print the text, and bind the author to write no secret into an exception: nothing would enforce it |
| Several starters: their checks run in the order of the names of the starters, and those of one starter in the order of their lines | `container.hpp` says at its top that the order of the lines, of the modules and of the starters never changes the result. The order of the list in `main` would break that for a report. The names do not | The order of the list: the same program with two lists would print two reports |
| `starter.check` with a function alone does not compile, with a sentence | That is the first guess of an agent who has seen `on_start`. `add` and `get` have such sentences already | The compiler's own words: "no matching function" |
| `.when(...)` after it, with any condition that a component of a starter may have | `ops.hpp` promises one fault that settings alone cannot tell: "`metrics` is included and `jumper::starters::telemetry` is not in the list". A check sees settings, and not the list. A condition does | No `.when`: that fault stays at the start only, and the promise of `ops.hpp` stays open |
| Only a starter has it. A user's module has none | A user's own rules stand in a field list, and what needs more stands in a constructor, which a fault of the start names with its line | `app.check(...)` too: an addition, when somebody needs it |
| The fault is the function's own: its code, its texts, its details | The starter knows its keys | A fixed code for all checks: a test could not tell two faults apart |

## 3. What it does not reach

- **A driver from outside.** `jumper::SqlDriver::check(address)` is a function of a component. The starter `sql` binds `jumper.datasource` to a
  struct of its own, which no public header names. The PostgreSQL driver sits in the same repository and can name it. The starter of a driver
  from outside cannot, so its `check` runs at the start only. **Not repaired here:** 0.1 has one driver. The repair is a public settings
  struct for `jumper.datasource` in `sql.hpp`, which is one more change to a signed header.
- **A wrong name of a health check** in the readiness group. `ops.hpp` already says that `--jumper-check` does not find it: the name is known
  only when the check is built.

- **Whether a rule holds for a setting that kept its default.** `json.hpp` says it for JSON: the rules are checked for every field, also for
  one that kept its default. `config.hpp` does not say it for settings. So the author of a check cannot tell from the header whether an
  empty default has passed `not_blank`. **Not repaired here:** it is a sentence of `config.hpp`, which this record does not change for
  another reason. It belongs to group E of the log.

## 4. The exact words

All in `container.hpp`, but for one sentence each in `sql.hpp` and `driver.hpp`, which section 5 has. In `container.hpp` one sentence is added at
`jumper::present`, and a few words at JUMPER-CTR-0001. Nothing else that stands there today changes.

| # | Where | The exact words | The reason | The price |
|---|---|---|---|---|
| 1 | `StarterRegistry::check`, new | "Adds a check of the starter's settings: what no rule of one field can say, such as two settings that must fit together, or an address in a form that the starter does not read. The function is a lambda that captures nothing. It takes each listed settings struct as `const T&`, and returns one jumper::Fault for each thing that is wrong" | Row 14 | One more call that a starter can make |
| 2 | The same, its seven rules | "It runs at the start, and in `--jumper-check` and `Application::check()`: after the settings are bound, and before any component is built (CLI-02). So it opens no port and no connection, and changes nothing. It may look at a file or a folder that a setting names. It does not wait." "It runs only when the starter is on. For one struct, the faults of its field list come first (CFG-05): a check that takes a struct whose binding gave a fault does not run, and it runs after the repair. A key under its prefix that nothing in the program knows counts as such a fault (CFG-04). The checks that take other structs still run, so one report can hold both kinds. No check reads a struct that is half bound." "A struct that it lists and that nobody binds with `settings<T>(...)` is a fault of the wiring, JUMPER-CTR-0001, as for a constructor that takes it." "A check of settings that only a default uses takes `.when(jumper::present<C>())`, with the class C of that default. A default that stepped aside is not present. That needs a class C that only the default gives. Beside `add_default<C>()`, a replacement gives a C too, and the check still runs: write `add_default<I, C>` there. So the check does not run in a test that replaces the default. The struct is still bound there, and the rules of its field list still hold." "Its faults stand in the same report as the faults of the wiring (CTR-05), each as the function wrote it. A fault names the key in a detail, says what to set, and never holds the value of a secret field (CFG-07)." "An exception that leaves the function is one fault with JUMPER-CTR-0009, and the other checks still run. The fault does not hold the text of the exception, which could hold a secret." "A starter may have several. The checks of several starters run in the order of the names of the starters, and those of one starter in the order of their lines. No check sees what another one found, so the order decides only the order of the faults. `.when(...)` after it gives one a condition of its own." | Section 2 | "Changes nothing" and "never holds the value of a secret" are duties of the author. Nothing enforces them |
| 3 | `AddedCheck::when`, new | "The check runs only when every condition holds, beside the conditions of the whole starter. It may ask anything that a component of a starter may ask: `starter.check(...).when(jumper::missing<Meter>())`." | The promise of `ops.hpp` | One more class in the header, with one function |
| 4 | The code, new | "`check_failed{"JUMPER-CTR-0009"}`: A check of a starter threw. Details: `starter` and `check` (the line of `starter.check`). The text of the exception is not among them: it could hold a secret (CFG-07)." | Section 2 | The author of a check that throws sees the line, and not what was thrown |
| 5 | Five sentences of the compiler, new. Four have a file in `examples/wrong` | "jumper: write plain types here, without &, * or const: jumper::deps<MailSettings>{}. The function still takes const T&" | AG-06: a wrong use fails in the user's line, with what to write | The first sentence has no file of its own |
| | | "jumper: a check of a starter reads settings, and nothing else: name one struct or more with a field list in jumper::deps<...>{}. No component is built when it runs. What needs a component belongs in a start function: .on_start(&T::start)" | | |
| | | "jumper: the function of a check is a lambda that captures nothing. What it reads comes from jumper::deps<...>{}" | | |
| | | "jumper: the function of a check takes each listed settings struct as const T&, in the same order, and returns std::vector<jumper::Fault>: one fault for each thing that is wrong, and none when all is well" | | |
| | | "jumper: name the settings that the check reads, before the function: starter.check(jumper::deps<MailSettings>{}, [](const MailSettings& mail) { return mail_faults(mail); })" | | |
| 6 | `jumper::present<T>()`, one sentence added | "A default that stepped aside gives nothing. So it does not count, and only another component can make T present." | The rule for a check of a default | None |
| 7 | The code JUMPER-CTR-0001, its detail `wanted_by` | "A component needs a type that nothing gives (CTR-02). Details: `wanted` (the type), `wanted_by` (the component, with its line, or the starter, with the line of its check), `related` (a replaced default, or a component that a condition kept away, with its line) and `starter` (the one that gives the type, when one is known)." | A check can want a struct that nobody binds | None |

Below the public names, `namespace detail` of the same header gets what carries them: a row for a check, one function of the writer that
keeps it, and the template that tests four of the sentences. The header also includes `<vector>`.

## 5. Not built yet

**Built (#30):** `starter.check`, its conditions, its order and JUMPER-CTR-0009. `postgres`, `ops`, `telemetry` and the server of `web` check what their
settings alone tell, and `Application::check()` finds those faults without a start. The starter `sql` has no rule over several keys of its own: its struct has
the rules of its fields, and the driver checks the address.

Still open:

- `--jumper-check` is not in the slice. Only `Application::check()` and the start find the faults.
- `migrate` has no starter in the slice, so its check is not built.
- The slice refuses `jumper::present` and `jumper::missing`, also on a check. So the example `check-the-settings-of-a-starter.cpp` is
  type-checked and cannot run.
- The starter `ops` finds the name of a health check that nobody has at the start only: the checks are components. The fault "`metrics`
  without the starter `telemetry`" is not built, because the slice has no endpoint `metrics`.
- The starter `postgres` checks the address without a condition. A program that lists this starter and puts a driver of its own in the place of
  `SqlDriver` is refused when the address is none of PostgreSQL. The contract has `.when(jumper::present<C>())` for that, which the slice refuses.
- A fault of a check has no detail `source`: the function gets the settings, and not the place where a value stood. The faults of a field have it.
- The address of a driver from outside is checked at the start, by `SqlDriver::check` (section 3).

## 6. The rest

- **Contracts.** CLI-02, CTR-05, CFG-05, CFG-07.
- **The cost if we are wrong.** A check that needs more than settings has no place, and its author goes back to a start function. That is today.
- **What would reopen it.** A second driver. A starter whose check needs a component.
- **Rows for the map.** Section 7 of `01-spring-map.md`: one row.
- **Where it shows.** `libs/container/include/jumper/container/container.hpp`, `examples/check-the-settings-of-a-starter.cpp`, and four
  files in `examples/wrong`. Also one sentence each in `libs/sql/include/jumper/sql/sql.hpp` and `libs/sql/include/jumper/sql/driver.hpp`.
