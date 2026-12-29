# Trial 1: one field list for JSON, settings and SQL rows

Issue #8. It tests D-04 (a field list beside each type) and D-16 (Glaze stays inside our own source files). This is throwaway code. Nothing may
build on it.

## Result

**It works on GCC 14, GCC 15, Clang 21 and MSVC 14.52.** One list feeds all three readers. Rules are checked for settings and JSON,
and not for SQL rows. The user's file builds as C++20 and cannot reach Glaze. Only `src/json.cpp` includes it, as C++23.

```cpp
struct Line { std::string sku; int quantity = 1; };
constexpr auto describe(jumper::type<Line>) {
    using namespace jumper;
    return fields(field<&Line::sku>(not_empty), field<&Line::quantity>(min(1), max(99)));
}
```

The name comes from the member pointer, so nobody types it twice. The earlier try in `docs/research/checks/desc` could not catch a wrong name string
beside the right field. This form has no name string.

| Mistake | What the compiler says |
|---|---|
| A field is not in the list | "the struct has a field that is not in its list. Add field<&T::name>(), or skip<&T::name>() to leave it out" |
| A misspelt field | The compiler's own error, in the user's line |
| A field listed twice, a field of another struct, a list for another struct | One sentence each |
| A rule that does not fit, such as `min(1)` on a string | "this rule does not fit the type of the field", with the rules that do |
| A class with a constructor | "only a plain struct can be described" |
| A nested type without a list | "this type has no field list" |
| Two lists for one type in one file | The compiler's own error |

GCC and Clang print the user's line next to our sentence. MSVC prints the sentence first and gives less of the way there.

**CFG-05 and DATA-02 hold in the trial.** `bind` reports wrong types, broken rules and unknown keys together, each with key, value, source and
rule. The value is hidden for a secret, and for an unknown key, which may hold one. `check_columns` needs no row, so a wrong query fails on an
empty table too. It names the column and the field.

## Compile time

One user file, no optimisation, best of three, measured on 2026-12-26 on a quiet computer. Each type has eight fields and is read and written
once. Linux shows processor time. MSVC shows clock time and no memory. An earlier run on a busy computer gave times up to three times as
long, so compare only numbers from one quiet run.

| In one file | GCC 14 | GCC 15 | Clang 21 | MSVC 14.52 |
|---|---|---|---|---|
| Standard headers alone | 1.7 s | 1.3 s | 1.6 s | 1.6 s |
| Our header alone | 1.5 s | 1.3 s | 1.5 s | 1.7 s |
| 50 types through our list | 3.4 s, 249 MB | 2.7 s, 262 MB | 2.7 s, 185 MB | 3.4 s |
| 200 types through our list | 8.3 s, 351 MB | 6.1 s, 376 MB | 6.5 s, 262 MB | 9.1 s |
| Glaze header alone | 4.8 s | 3.9 s | 3.8 s | 3.8 s |
| 50 types through Glaze itself | 17.2 s, 710 MB | 16.8 s, 705 MB | 14.5 s, 646 MB | 14.4 s |

Our header costs about the same as the standard headers it includes. Above the header, a described type costs 25 to 40 ms. The same type through
Glaze itself costs 210 to 260 ms.

## Speed of JSON

One order of 1,002 bytes, optimised, best of ten rounds.

| | Ours, GCC 14 | Glaze itself, GCC 14 | Ours, Clang 21 | Glaze itself, Clang 21 |
|---|---|---|---|---|
| Read | 3.3 µs | 0.9 µs | 3.3 µs | 1.1 µs |
| Write | 2.3 µs | 0.8 µs | 2.7 µs | 1.1 µs |

Walking a table costs a call per field, so it is two and a half to four times slower than code made for one type. At 3.3 µs, one core still reads about
300,000 such orders per second. The thin slice shows whether that matters beside the database and the network.

## What the design must take from this

1. **The compiler sees each field once.** The list becomes a plain table, and code in `src/` walks it. No template sees a user's type twice.
2. **No `std::tuple` and no recursion in the header.** The first version had both. They took most of the time in Clang's own
   profile. Without them the same file took less than half as long, in one run each.
3. **The names must follow one rule.** The trial turns `time_to_pay` into `timeToPay` in JSON, `time-to-pay` in settings and `time_to_pay` in SQL.
   `named{"..."}` replaces the field name before that. This needs a decision in step 4.
4. **A secret is a property of the field.** It covers everything inside that field, also in a nested struct, a list
   or an optional. The value never reaches a fault, and `write_json` prints `******`. An API that must return a secret needs
   another way to say so.

## What it cannot do

- Describe a C array, a base class, a private field or a class with a constructor. The field count works only on plain structs.
- Catch two different lists for one type in two files. The linker keeps one of them. `02-architecture.md` says that must fail the build, so
  step 4 must find a check or change the rule.
- Accept a nested type whose list comes later in the file. The nested type goes first.
- Put a rule on an optional field. `min(1)` on a `std::optional<int>` does not compile, although it has a clear meaning.
- Catch two fields with one outside name. `field<&T::a>(named{"b"})` beside a field `b` compiles, and the JSON then holds `b` twice.
- Say that a value is required. A JSON body without a field is accepted, and the field keeps its default. Nothing tells the two apart.
- Name a template type. A field of `Page<int>` is reported as `int::n`.
- Catch two columns with one name, as a join can return. The first one wins.

## What it did not try

Enums, maps, dates, exact decimals (`numeric` goes into a `double` here) and variants. JSON stops at its first wrong type, and reports broken
rules together. Settings accept only the exact key, so relaxed binding and environment variables are still open.

Three smaller points. `min` and `max` clash with the Windows macros of the same name, unless the user defines `NOMINMAX`. The parser is
lenient in two places: it reads the setting `+-5` as -5, and it accepts an unknown JSON key with a broken escape. Glaze is out of the user's sight,
but its compiled templates sit in our static library, so a user who links another version of Glaze could get clashing symbols. Nobody tried that yet.

## Run it

```bash
bash trials/descriptions/run.sh                                                 # Visual Studio 2026
bash scripts/lane.sh gcc-14 bash trials/descriptions/run.sh                     # or gcc-15, clang-21
bash scripts/lane.sh gcc-14 bash trials/descriptions/measure/run.sh             # compile time; add "speed" for JSON
```

The tests can fail. Eight planted faults each turned the right test red on GCC 14: no check for a forgotten field, no check that a rule fits, Glaze
visible to the user, a secret in a fault, a value inside a secret struct in a fault (twice: settings and
rules), a wrong column type accepted, and only the first fault reported.
