# D-39. How does a program read its settings?

Proposed 2026-12-27 by the designer of issue #13, and changed on 2026-12-27 after the first and after the second review. Closed in part on 2026-12-28: only the points directly under the owner's answer. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-28:** "Ja vir al sewe, en ek teken" (yes to all seven, and I sign).

- A misspelt environment variable is ignored. CFG-04 has its new wording.

The rest of this record is the proposal. Only the points above are decided.

- **The proposal:** `jumper::Config` is a value that never changes after it is read. `Config::load(argc, argv)` reads the standard sources.
  `Config::of({...})` holds exactly the given values: no file, no environment and no command line. A test uses it, so that nothing of the machine
  leaks in. `with({...})` gives a copy with values on top, which is the "test override" of CFG-01. `bind<T>("prefix")` fills a struct through its
  field list, and throws one error with every fault.
- **No read of one key.** `config.get("orders.max-lines")` does not compile, and the sentence says to bind a struct. *The reason:* a key that is read by
  name has no type, no rule, no description and no place in the schema (CFG-10), and the check for unknown keys (CFG-04) cannot know it.
  *The cost if we are wrong:* a starter that needs one loose key writes a struct with one field. If that hurts, a typed `value<T>("key")` is an addition.
- **Which keys are known (CFG-04).** A key is known when a field has it, or when a condition names it: `jumper::property("mail.enabled")` beside a
  struct that is bound to `mail`. The schema lists both. The first design knew only fields, so a starter with a switch under its own prefix could
  not start.
- **The settings of a part that is off stay known.** A starter or a component that a condition switched off keeps its keys: a wrong key under its
  prefix still stops the start, and the schema lists it. Its values are not bound, and its rules are not checked, so a required value may be absent.
  A starter that is not in `main` has no known prefix, and its keys are ignored.
- **An unknown environment variable never stops the start.** CFG-04 holds for a file, for the command line and for the values of a test. A platform
  sets variables of its own: Kubernetes sets `ORDERS_PORT` for a service with the name `orders`. A variable that matches a field is bound, and one
  that matches the key of a condition counts for that condition, whoever set it: `MAIL_ENABLED=false` switches off what asks for
  `jumper::property("mail.enabled")`. *The cost:* a misspelt variable is ignored, as in Spring. `--jumper-config` shows which values arrived.
  **CFG-04 now says:** "An unknown key under a known prefix, in a file, on the command line or in a test's values, stops startup. The
  error gives the source file, the line and the closest known key. An environment variable that matches no field and no condition is ignored."
- **A `bool` reads Spring's words:** `true`, `on`, `yes` and `1`, and `false`, `off`, `no` and `0`, in small or capital letters.
- **A duration that the field cannot hold exactly is refused,** with `JUMPER-CFG-0002`: `90m` for a field in `std::chrono::hours`. Spring's field
  is always exact, so it has no such case. *The reason:* a value that is rounded without a word is a wrong value.
- **The arguments of a host.** `Config::load(argc, argv)` takes every argument of the form `--key=value` as a setting, and ignores every other
  argument. So a host's own argument is a fault only when its key lies under a prefix that a field list knows. A host that wants none of that
  hands over its own pairs with `Config::of`.
- **The values as JSON are a question to the application, not to `Config`.** Only an application knows the field lists, and so which value is a
  secret (CFG-07). `Application::config()` and `--jumper-config` answer it (P-09).
- **Spring's keys, with our first word.** A key that Spring calls `spring.<something>` is `jumper.<something>` here, with the same meaning:
  `jumper.profiles.active`. A key without that first word keeps its name: `logging.level.<name>`, `server.port`. The environment variable follows:
  `JUMPER_PROFILES_ACTIVE`. *The reason:* "Spring" never appears in a name (AGENTS.md), and one rule is easier to hold than a list.
- **The "packaged file" of CFG-01 is `application.yaml` beside the program.** A C++ program has no archive that holds a file. The "external file" is
  `application.yaml` in the working folder and in `config/` there, as in Spring.
- **Inside an application nobody calls `bind`.** A module writes `app.settings<T>("prefix")`, and a component takes `const T&`, or a T by value.
  So every bound struct is known before anything is built.
- **It rules out** a global configuration object, a setter, and a watcher in 0.1 (CFG-08 and CFG-09 are in a later release). A live setting will be a
  new type that a component asks for. It does not change `Config`.
- **Rows for the map:** `Environment.getProperty` and `@Value`, and keys that start with `spring.`. They are in section 7 of `01-spring-map.md`.
- **Where it shows:** `libs/config/include/jumper/config/config.hpp`, `examples/bind-settings.cpp`, `examples/write-a-starter.cpp`,
  `examples/wrong/read_one_key.cpp`.
