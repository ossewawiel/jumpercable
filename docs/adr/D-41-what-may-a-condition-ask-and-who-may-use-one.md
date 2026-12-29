# D-41. What may a condition ask, and who may use one?

Proposed 2026-12-27 by the designer of issue #13, and changed on 2026-12-27 after each of three reviews. Closed in part on 2026-12-28: only the points directly under the owner's answer. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-28:** "Ja vir al sewe, en ek teken" (yes to all seven, and I sign).

- `off`, `no` and `0` switch a component off, like `false`. This is a chosen difference from Spring.
- A setting or a profile may switch a user's own component.
- The start fails when two starters offer the same default.

The conditions trial left three questions. This record answers them, and it changes one answer of the trial.

- **The conditions.** `jumper::property("key")` holds when the key is set and is not `false`, `off`, `no` or `0`, in small or capital letters: the
  words that a `bool` field reads as false. **This differs from Spring, and the owner chose it.** Spring compares the value with `false` only, and
  ignores capitals. In a YAML file an unquoted `off` or `no` still switches the condition off there, because the YAML reader turns it into false
  before the condition sees it. In the environment and on the command line `off` stays a text, and counts as set. *The reason for one rule:* the
  same word then means the same thing in every source, and a condition agrees with a `bool` field that is bound to the same key.
  *The cost if we are wrong:* a port from Spring that sets `FEATURE=off` in the environment and relies on "set" gets the opposite. The map has the row.
  `.is("value")` asks for one value, in small or capital letters as in Spring, and `.or_unset()` also
  holds when no source sets the key. `jumper::profile("name")` holds when the profile is active. `!` before either gives the opposite.
  `jumper::present<T>()` and `jumper::missing<T>()` ask whether another component gives a T. `jumper::starter("name")` asks whether a starter is on.
  The meaning follows Spring's conditions on a property, on a profile and on a component. The names are ours (D-28).
- **Every text of a condition is a string literal or an array with static storage.** The library keeps the pointer. The parameter is a type that the
  compiler builds while it compiles, and it refuses the address of a local array there. The first design took any array, so a local one compiled
  and dangled. The same type guards the name of a starter, `yields_to` and `wins_over`.
- **A user's own component may ask about settings and profiles, and about nothing else.** The trial allowed no condition at all on a user's
  component. *Why this differs:* both applications that judge 0.1 need it. The probe has a user component behind a property. PetClinic REST chooses its
  repositories by profile. And three fresh agents, each with only the headers, all looked for "this class in the profile dev, the other one
  everywhere else". That is now two lines: `.when(jumper::profile("dev"))` and `.when(!jumper::profile("dev"))`.
  *Why it is still safe:* a setting does not depend on a component. The library decides the setting conditions first, from the settings alone. After
  that step, the user's components are fixed, and the conditions of the starters rely on them as before. So the result never depends on an order
  (APP-05). `present` and `missing` on a user's component do not compile, and the sentence says to write a starter.
- **A component whose condition does not hold is not there at all.** It replaces no default: the default of a starter stays. Nothing can need it.
- **Rival defaults are an error.** Two starters have a default for one type, and both are on. The application does not start, and the fault names both
  (`JUMPER-CTR-0004`). One of the two says `yields_to("other")`, or `wins_over("other")`, and then it starts. In Spring the first one wins without a word.
  *The reason:* "first" would be the order of the list in `main`, and that order must not matter (APP-05).
- **A setting switches a starter off only when its author wrote that condition.** `starter.when(jumper::property("mail.enabled").or_unset())`.
  There is no key that switches off any starter by name. *The reason:* a starter is on because `main` names it (D-15). A second switch in a file far
  away hides why a program behaves as it does.
  *The cost if we are wrong:* an operator who must switch off a starter without a new build cannot. A general key is an addition.
- **A profile condition takes one name.** Spring also accepts `a & b` and `a | b`. Two conditions on one component mean "and". There is no "or":
  a component that belongs to two profiles is added behind a property that both profiles set. *The cost:* that is one more line in two files.
- **Rows for the map:** the order of auto-configurations, `spring.autoconfigure.exclude`, profile expressions, and conditions on a user's own
  component. They are in section 7 of `01-spring-map.md`.
- **Where it shows:** `libs/container/include/jumper/container/container.hpp`, `examples/write-a-starter.cpp`, `examples/choose-by-profile.cpp`,
  sketch 15 of `examples/sketches/container.cpp`, `examples/wrong/user_component_asks_about_a_component.cpp`,
  `examples/wrong/condition_with_a_local_text.cpp`.
