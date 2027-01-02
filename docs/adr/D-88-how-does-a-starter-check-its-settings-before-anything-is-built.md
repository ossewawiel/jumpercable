# D-88. How does a starter check its settings before anything is built?

Proposed 2027-01-02 by the designer of issue #26. Nothing here is decided: only the owner closes it, and the header that it changes is signed (D-09).
This is row 14 of `docs/releases/0.1/thin-slice.md`, section 2.

- **The question.** Three signed headers promise that `--jumper-check` finds a fault in the settings of a starter without building a component:
  JUMPER-SQL-0016 in `sql.hpp` and `postgres.hpp`, and JUMPER-OPS-0001 in `ops.hpp`. CLI-02 is the contract behind them. A starter can list
  components and settings. It has no place for a check.
- **What the slice does.** The check runs in a start function. So its faults come at the start only, below a fault JUMPER-APP-0002, "a start
  function threw", and `--jumper-check` finds none of them.
- **The proposal.** One line in the function of a starter:

      starter.check(jumper::deps<MailSettings>{}, [](const MailSettings& mail) { return mail_faults(mail); });

  The function gets bound settings and gives faults. It runs when the settings are bound and before any component is built: at the start, in
  `--jumper-check`, and in `Application::check()`. The example is `examples/check-the-settings-of-a-starter.cpp`.

## 1. The options

| | What a check gets | Its price |
|---|---|---|
| A | No check. A start function does it, as in the slice | Three signed headers promise what no starter can do |
| **B, recommended** | Settings structs, named in `jumper::deps`, each bound and checked by its field list | A check reaches only what a struct holds. See section 3 |
| C | The whole `jumper::Config`, to read a key by its name | `Config::get` is refused on purpose: a key by its name has no type, no rule and no place in the schema. A check would also not know which value is a secret |
| D | Components too | Then `--jumper-check` builds something, and CLI-02 says that it opens no port and no connection |

## 2. The smaller choices

| The choice | Why | The other way, and its price |
|---|---|---|
| The function is a lambda that captures nothing | The library keeps no object of the starter. A making function has the same rule, with the same sentence of the compiler | A function pointer: the library would keep it. The lambda may call a named function, so a test can call that one alone, as the example does |
| Only settings in `jumper::deps`. A component there does not compile | Nothing is built when the check runs | Option D |
| It runs only when each of its structs was bound without a fault | A check never reads a struct that is half bound. The faults of a field list come first and alone. CTR-05 allows a fault that shows after the first repair | Run it anyway: a check would judge a default that the operator did not mean |
| An exception that leaves the function is one fault, JUMPER-CTR-0009, and the other checks still run | A check builds texts, so it can throw. One broken check must not hide the faults of the others | `noexcept` by force: a check that runs out of memory would end the process. Or let the exception pass: the run would end at the first one |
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

## 4. The exact words

All in `container.hpp`. Nothing that stands there today changes.

| # | Where | The exact words | The reason | The price |
|---|---|---|---|---|
| 1 | `StarterRegistry::check`, new | "Adds a check of the starter's settings: what no rule of one field can say, such as two settings that must fit together, or an address in a form that the starter does not read. The function is a lambda that captures nothing. It takes each listed settings struct as `const T&`, and returns one jumper::Fault for each thing that is wrong" | Row 14 | One more call that a starter can make |
| 2 | The same, its five rules | "It runs at the start, and in `--jumper-check` and `Application::check()`: after the settings are bound, and before any component is built (CLI-02). So it opens no port, no file and no connection, and it does not wait." "It runs only when the starter is on, and when each struct that it takes was bound without a fault. The faults of a field list come first and alone (CFG-05), and no check reads a struct that is half bound." "Its faults stand in the same report as the faults of the wiring (CTR-05), each as the function wrote it. A fault names the key in a detail, says what to set, and never holds the value of a secret field (CFG-07)." "An exception that leaves the function is one fault with JUMPER-CTR-0009, and the other checks still run." "A starter may have several. They run in the order of their lines. `.when(...)` after it gives one a condition of its own." | Section 2 | "Opens no file" and "never holds the value of a secret" are duties of the author. Nothing enforces them |
| 3 | `AddedCheck::when`, new | "The check runs only when every condition holds, beside the conditions of the whole starter. It may ask anything that a component of a starter may ask: `starter.check(...).when(jumper::missing<Meter>())`." | The promise of `ops.hpp` | One more class in the header, with one function |
| 4 | The code, new | "`check_failed{"JUMPER-CTR-0009"}`: A check of a starter threw. Details: `starter`, `check` (the line of `starter.check`), and `said` with the text of the exception." | Section 2 | None |
| 5 | Three sentences of the compiler, new, each with a file in `examples/wrong` | "jumper: a check of a starter reads settings, and nothing else: name one struct or more with a field list in jumper::deps<...>{}. No component is built when it runs. What needs a component belongs in a start function: .on_start(&T::start)" | AG-06: a wrong use fails in the user's line, with what to write | None |
| | | "jumper: the function of a check is a lambda that captures nothing. What it reads comes from jumper::deps<...>{}" | | |
| | | "jumper: the function of a check takes each listed settings struct as const T&, in the same order, and returns std::vector<jumper::Fault>: one fault for each thing that is wrong, and none when all is well" | | |

Below the public names, `namespace detail` of the same header gets what carries them: a row for a check, one function of the writer that
keeps it, and the template that tests the three sentences. The header also includes `<vector>`.

## 5. Not built yet

- The library has no body for the function that keeps a check. A program that calls `starter.check` compiles and does not link. The example is
  type-checked, as every example is.
- The starters `sql`, `postgres` and `ops` still check in a start function. Their three promises hold when each moves its check to this line.

## 6. The rest

- **Contracts.** CLI-02, CTR-05, CFG-05, CFG-07.
- **The cost if we are wrong.** A check that needs more than settings has no place, and its author goes back to a start function. That is today.
- **What would reopen it.** A second driver. A starter whose check needs a component.
- **Rows for the map.** Section 7 of `01-spring-map.md`: one row.
- **Where it shows.** `libs/container/include/jumper/container/container.hpp`, `examples/check-the-settings-of-a-starter.cpp`, and three
  files in `examples/wrong`.
