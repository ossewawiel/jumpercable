# Trial 2: the component list

Issue #9. It tests D-05 (a registry with listed dependencies) with components spread over several module files. This is throwaway code. Nothing
may build on it.

## Result

**It works on GCC 14, GCC 15, Clang 21 and MSVC 14.52.** 200 components in 10 files build, start and stop. The list costs 3 to 10 ms of
build time per component above the same wiring written by hand. Module files build as C++20, and all graph work sits in `src/`, as C++23.

```cpp
void orders(jumper::Registry& app) {
    app.add<SqlStore>(jumper::deps<Clock>{}).as<Store>();
    app.add<Orders>(jumper::deps<Store, Clock>{});
}
int main(int argc, char** argv) { return jumper::run(argc, argv, starters::storage, orders); }
```

A starter writes `app.add_default<Store, SqlStore>(...)`: SqlStore is the default Store.

| Contract | In the trial |
|---|---|
| CTR-01 | Five modules in all 120 orders give the same graph and the same order of construction. Faults come in the same order too |
| CTR-02 | Holds, except for one word. See "Questions for the owner" |
| CTR-03 | Both candidates with file and line. A tag tells them apart: `.tag<Archive>()` and `jumper::tagged<Archive, Store>` |
| CTR-04 | The full path, with a line for each component on it |
| CTR-05 | **Holds in part.** Five planted faults of three kinds come in one report, and nothing is built. Two kinds of circle can stay hidden, below |
| CTR-06, CTR-07 | Last built, first destroyed, also after a constructor throws. The process exits with 1. A host can start again afterwards |
| CTR-08 | A user component replaces a starter's default. The graph names both |
| CTR-10 | `program graph` prints JSON and builds nothing. A list with faults prints too |
| CTR-11 | "the listed dependencies do not match a constructor of this component", with what to write instead. It checks what C++ accepts, below |

These also fail to compile, with one sentence each: a `&` in the list, `const` in `.as<...>()`, an abstract class, `.as<T>()` for something that
is no base class, `get<T>()`, and a module that is no function. GCC and Clang also print the user's line.

## Cost

Measured on 2026-12-26 on a quiet computer. Build time is without optimisation, best of three. Linux shows processor time. MSVC shows clock
time, from two runs. Program size and start are from an optimised build. The sum covers the 10 module files, without `main` and the library.

| | GCC 14 | GCC 15 | Clang 21 | MSVC 14.52 |
|---|---|---|---|---|
| `<string>` alone, then with our header | 0.49 s, 0.41 s | 0.51 s, 0.49 s | 0.42 s, 0.46 s | 0.81 s, 0.75 s |
| 200 by hand, sum of 10 files | 5.2 s | 6.0 s | 5.1 s | 7.5 and 8.5 s |
| **200 through the list, sum of 10 files** | 6.7 s | 6.7 s | 5.8 s | 9.4 and 9.1 s |
| 200 through the list, slowest file | 0.71 s | 0.81 s | 0.70 s | 1.06 s |
| 1,000 through the list, one of 10 files | 1.94 s | 1.41 s | 1.10 s | 1.38 s |
| Program with 200 by hand | 38 KB | 42 KB | 34 KB | 152 KB |
| Program with no component, with the library | 190 KB | 202 KB | 143 KB | 571 KB |
| **Program with 200 through the list** | 278 KB | 294 KB | 252 KB | 648 KB |
| Start with 200: read and check, then build | 0.32 + 0.02 ms | 0.30 + 0.02 ms | 0.35 + 0.02 ms | 1.75 + 0.05 ms |
| Start with 1,000: read and check, then build | 1.66 + 0.16 ms | 1.50 + 0.12 ms | 1.76 + 0.12 ms | 2.59 + 0.23 ms |

- **The Windows start time does not grow with the list as it does on Linux.** This trial did not look into why, so read it as "a few milliseconds".
- **The header is nearly free.** It includes five small standard headers, and no container, string or function type. The difference is smaller
  than the noise: our header sometimes measured faster than nothing.
- **A component adds 0.35 to 0.55 KB to the program.** The earlier prototype added 1.4 KB in another test program.
- **The library itself is the larger part**, at 100 to 160 KB on Linux. This trial did not look into why.

## What the design must take from this

1. **`add` turns a component into one row of plain data** and passes it to `src/`. Only four small functions per component stay in the user's file.
2. **A type is known by the address of a variable, `identity<T>`.** Names and `type_info` are not safe. Two files may each have a private
   class called `Local`, in an unnamed namespace or inside a static function. Clang on Linux calls the `type_info` of both equal, and the mangled names
   can be equal on every compiler. One component then received the other's object, without a message. The address kept them apart on GCC 14,
   Clang 21 and MSVC, also optimised. The variable is not `const`, because a linker may fold equal constants.
3. **The address does not work across every shared library, and it can fail without a message.** It worked with modules in a Linux shared
   library with default visibility. With hidden visibility, or in a Windows DLL, each library has its own address for `Store`. The reviewer put a starter
   with its default store in such a library, and the user's own store in the program. Nothing was reported, and both stores ran, one for each side. That
   breaks CTR-08. Step 4 must choose: refuse modules in such libraries, or find an identity that crosses them.
4. **A module can list an interface that it only declares**, because nothing asks for the size of the type.
5. **What a header can or cannot see must never change the registry's code.** The first version took the starter's name from a function beside
   the interface. A file that only declared the interface compiled the same template with another meaning, and the link order decided the message for both. The
   names now sit in one table in `src/`. The library's build must write that table from the starters' own lists.
6. **`.as<T>()` must store the cast.** With two base classes, the address of the interface differs from the address of the object.
7. **A default says what it stands in for, and steps aside as a whole.** Only a user component of that type, or of its own class, replaces it.
   Its further types do not count, because many components may give the same small interface, such as a health check. If the user adds such a check
   too, a component that asks for "the" health check gets an ambiguity.
8. **The order of construction follows the names** where dependencies leave a choice, and then everything else that a row shows. Two rows can
   tie only when they look the same in the graph.

## Questions for the owner, in step 4

- **CTR-02 needs other words.** It asks for "both source lines" of a missing dependency. A type that nobody registered has no line, and C++20
  cannot say where a class is defined. The trial gives the line of the component that wants it, and the line of a related component when there is one,
  such as a replaced default. Proposal: use those words.
- **May a component that asks without a tag get a tagged one?** Here it may, when it is the only one, as in Spring. So a plain `Store` can
  turn out to be the archive.
- **Must a tag protect a default?** Here a tag plays no part when a user component replaces a default, as in Spring. So a tagged user component replaces a
  default without a tag. And a starter with two tagged defaults, such as a main store and an archive, loses both when the user replaces one. The
  other is then reported as missing, and the advice to add its tag does not help, because a component holds one tag.

## What it cannot do

- **Notice a dependency that the constructor makes optional.** `Maybe(Clock&, Mailer* = nullptr)` with only `Clock` listed compiles, and the
  pointer stays null. So does a plain struct with a pointer field. A plain struct with a reference field is caught.
- **Notice a constructor that takes a component by value.** It gets a copy. That is right for settings and wrong for a pool.
- **Be stricter than C++.** A list passes when C++ can make the call. `deps<SqlStore, Store>` fits a constructor with two `Store&`. A constructor that
  takes anything accepts any list. One that takes `const Other&`, where Other converts from the listed type, gets a temporary, and a stored
  reference to it dangles.
- **Give a constructor a pointer.** Components arrive by reference. The error says so.
- **Report every circle.** With X → Y → Z → X and X → Z → X, the first run shows one. An ambiguous need also hides a circle that runs through it.
  The rest appears after the first repair. CTR-05 needs more work here, or a limit in its words.
- **Group faults.** A missing type that 50 components need gives 50 faults. A module that is listed twice gives an ambiguity for each
  component that needs something from it, and no hint that the module is there twice.
- **Shorten file paths.** The program holds the path of each module file as the compiler received it, which can show a folder of the build machine.

## What it did not try

Factory functions for a component, settings as a component, an object that the host already owns, CTR-09, and starting components in
parallel. Conditions are trial 3, and wrappers are trial 5.

## Run it

```bash
bash trials/container/run.sh                                                    # Visual Studio 2026
bash scripts/lane.sh gcc-14 bash trials/container/run.sh                        # or gcc-15, clang-21
bash scripts/lane.sh gcc-14 bash trials/container/tests/faults.sh 1             # planted faults, parts 1 to 4
bash scripts/lane.sh gcc-14 python3 trials/container/measure/measure.py         # on Windows: python, in a Visual Studio prompt
```

The tests can fail. `tests/faults.sh` plants 24 faults, one at a time, and each turned a test red on GCC 14. The tests also ran clean under the
address and undefined-behaviour sanitizers, and with the modules in a shared library, both on GCC 14. No script here repeats those two.
