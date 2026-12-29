# Trial 3: conditions and starters

Issue #10. It tests the rule "collect everything first, then decide" from `docs/spec/02-architecture.md`, section 2.3. This is throwaway code.
Nothing may build on it.

## Result

**It works on GCC 14, GCC 15, Clang 21 and MSVC 14.52, and the link order cannot change the result.** Where the result would depend on an
order, the program does not start, and the report names both sides.

```cpp
void storage_parts(jumper::Parts& it) {
    it.when(jumper::property("store.url"));                      // for the whole starter
    it.add_default<Pool>();
    it.add_default<Store, SqlStore>(jumper::deps<Pool>{});       // steps aside for any other Store
    it.add<StoreCheck>(jumper::deps<Store, Metrics>{}).when(jumper::present<Metrics>());
}
inline constexpr jumper::Starter storage{"storage", storage_parts};

int main(int argc, char** argv) { return jumper::run(argc, argv, starters::storage, starters::web, orders); }
```

There are four conditions: `property("key")` with `.is("value")` and `.or_unset()`, `present<T>()`, `missing<T>()` and `starter("name")`.

| Contract | In the trial |
|---|---|
| APP-05 | Six starter libraries, linked and listed in three different orders, print the same report byte for byte, for all 8 mixes of three settings. The other cases try every order of their list |
| APP-06 | `program conditions` prints JSON. Each starter is active or not, each component is used or not, and each condition says what it asked, whether it holds and why |
| CTR-08 | The user's own `Store` replaces the default of every starter. The report says `MemoryStore (yours) gives Store` |

## Why the order cannot matter

1. **Pass one only collects.** Modules and starters write rows. A condition is a row too, not a function that runs.
2. **Pass two gives each starter and component an answer: yes, no, or open.** Everything starts open. An answer is given only when nothing that is
   still open can change it, and it never changes again. So the work can be done in any order.
3. **What stays open at the end waits for itself.** That is a circle, and it is an error.

A second solver, written apart from the first, judges this. It tries every on/off mix of a small random program and keeps the mixes in which each
part is on exactly when its conditions hold. Starters can bring the same class, and can yield to several others. In 180,000 random programs, the decision
was always one of those mixes. When no starter yielded to another, it was the only one. When a starter yields, the search does not check which side
won, and it makes no rings. `tests/works.cpp` covers both. About a third of the programs stayed undecided, and each of those had a fault in the report.

## What the design must take from this

1. **A condition is itself the dependency.** The specification says that starters declare dependencies on each other. That is not needed for a
   question: whoever asks about `Metrics` waits for everybody who can give `Metrics`. A forgotten declaration is a trap that no longer exists.
2. **Decide about each component, not about each starter.** `web` adds timing when metrics are present, and `metrics` adds a page when a server is present.
   Between whole starters that is a circle. Between components it is not.
3. **One case does need a declaration: two starters with a default for the same type.** One of them says `yields_to("storage")`, or `wins_over("storage")`
   when it cannot change the other one. The named starter need not be in the program. Yielding settles defaults and nothing else. If nobody says
   it, that is the error "rivals". A user's own component ends the quarrel. Starters that yield in a ring are an error too.
4. **Write the reasons after the decision, against the final set.** A reason that was noted during the work can be out of date at the end. The search checks
   that a used part has only reasons that hold, and that an unused part has one that does not.
5. **The report does not print the value of a setting,** because it can be a secret. It says "is set, but not to redis". A reader learns a value only when it
   equals the text that the starter's author wrote in the condition, or "false".
6. **A missing component must name the condition that kept it away.** `Orders needs Mailer, and nothing gives it. SmtpMailer (from mail) could, but mail.host is
   not set`. This is the message that a user needs most, and it costs four lines.
7. **A local name in our header can break the user's build.** MSVC warned about a local variable `names`, because the user's file had a global `names`. With
   warnings as errors, that stops the user. Step 4 must build a header test with common global names, on `/W4`.

## Questions for the owner, in step 4

- **Are rival defaults an error?** In Spring, the starter that comes first wins and the program starts. Only its condition report shows it. Here the program does not start until somebody chooses.
  It is stricter, and it needs a row in `docs/spec/01-spring-map.md`.
- **May a user's own component have a condition?** In Spring it may. Here it may not, and the compiler says to put the component into a small starter
  of your own. The reason: a user's component is then a fixed point that every condition can rely on.
- **May a setting switch a starter off?** Spring has a property for that. Here a starter is off only when it is not in `main` (D-15), or when
  its author gave it such a condition.

## What it cannot do

- **Choose between two rivals from the outside.** If neither starter's author says who goes first, the user must take one out or add an own component. The user cannot
  say "take the one from storage".
- **Settle two whole starters that each ask `missing<Store>()`.** Yielding works between components. The report calls it a circle. The author must put the condition on
  the component, which `add_default` does.
- **Notice a misspelt name.** With a wrong key, the part is off and the report says that the key is not set. With `.or_unset()`, the part is on. A wrong
  name in `starter()` gives "is not in the list in main". A wrong name in `yields_to()` shows only as rivals, and the report does not mention the name. The
  configuration module must know all keys anyway (CFG-04).
- **Show every fault at once.** A component that waits for the circle is not decided, so its own faults show after the repair.
  Two starters with one name hide circles and rivals too. If such a pair also comes from one source line, the list order can show in the JSON.
- **Ask "this or that".** Several conditions always mean "and".

## Cost

Optimised build on the owner's machine. The compile times are without optimisation, and the best of five.

| | GCC 14 | GCC 15 | Clang 21 | MSVC |
|---|---:|---:|---:|---:|
| Decide about 30 starters with 120 components | 0.23 ms | 0.23 ms | 0.25 ms | 0.46 ms |
| Decide about 100 starters with 400 components | 0.79 ms | 0.73 ms | 0.88 ms | 1.52 ms |
| Each component adds | 315 bytes | 315 bytes | 408 bytes | 358 bytes |
| The library, on top of an empty program | 197 KB | 213 KB | 153 KB | 483 KB |
| Compile a file with ten defaults and twenty conditions | 0.13 s | 0.12 s | 0.11 s | 0.20 s |
| Compile a file with two classes and no framework | 0.02 s | 0.02 s | 0.03 s | 0.06 s |

The library's size is close to that of trial 2, and the two were not measured together. This trial did not look into what fills it.

## What it did not try

Building the components, which trial 2 did. Two used components that both give a needed type, which trial 2 reports as an ambiguity. Tags, together with conditions. Conditions that a starter's author writes as a function: such a function could read
a clock or a file, and then the same configuration could give two results. Reading settings from files or the environment. Starters inside a
Windows DLL, where trial 2 found that a type loses its identity.

## Run it

```bash
bash trials/conditions/run.sh                                                    # Visual Studio 2026
bash scripts/lane.sh gcc-14 bash trials/conditions/run.sh                        # or gcc-15, clang-21
bash scripts/lane.sh gcc-14 bash trials/conditions/tests/faults.sh 1             # planted faults, parts 1 to 3
bash scripts/lane.sh gcc-14 python3 trials/conditions/measure/measure.py         # on Windows: python, in a Visual Studio prompt
```

The tests can fail. `tests/faults.sh` plants 31 faults, one at a time, and each turned a test red on GCC 14. The tests also ran clean under the address and
undefined-behaviour sanitizers on GCC 14. No script here repeats that run, or the search with 180,000 programs.
