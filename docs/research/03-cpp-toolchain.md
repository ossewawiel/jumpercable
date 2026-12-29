# 03 — C++ toolchain reality, and Spring-like mechanisms without runtime reflection

Research date: 2026-12-24.

**Evidence tags.** `[R]` = read in the linked source. `[C]` = compiled and run for this report (section 11 lists compilers and commands). `[I]` = inferred, or recalled without a source; treat as an assumption. "not found" = searched, nothing solid.

---

## 0. Verdicts

| # | Question | Verdict |
|---|---|---|
| 1 | Language floor | C++23, restricted to a named subset (section 1.4). It is realistic only since November 2026: MSVC 14.52 is the first MSVC with a non-preview `/std:c++23` `[R]`. |
| 2 | Minimum toolchain | GCC 14 floor and GCC 15 as reference; Clang 20+; MSVC 14.52 (Visual Studio 2026 18.12); CMake 3.28 floor, 4.5 reference; Ninja 1.11+. |
| 3 | Modules | Headers are the product. Ship an optional named-module wrapper over the same headers. Never require `import std`. |
| 4 | Wiring | One plain-C++ composition form. It can be written by hand or by an agent, or emitted by a build-time generator that reads annotation macros. |
| 5 | Strongest rival | The same explicit composition code with **no generator at all**. |
| 6 | C++26 reflection | A real future *backend*, not a foundation. Only GCC ships it. One application source compiled unchanged under both mechanisms `[C]`, but reflection cannot discover components across translation units and cannot create proxies. |
| 7 | C++26 status | **Not published.** The first DIS ballot failed in October 2026, mostly over contracts. A revised text goes to a second ballot `[R]`. |
| 8 | Errors | `std::expected` for expected domain outcomes at handler, repository and service boundaries. Exceptions for broken invariants, infrastructure faults and startup. The framework converts both at one edge. |
| 9 | Distribution | Source-only, through a vcpkg registry owned by the project. No ABI promise. |
| 10 | Safety | Regulators advise that *new* product lines use memory-safe languages. The credible answer is a published roadmap plus hardening on by default, not a claim that modern C++ is memory-safe. |

---

## 1. Versions and feature support

### 1.1 Current stable versions

| Tool | Current | Date | Source |
|---|---|---|---|
| GCC | 16.2 (15.3 and 14.4 also maintained; 17 in development) | 2026-08-07 | https://gcc.gnu.org/ `[R]` |
| Clang/LLVM | 23.1.8 (24 in development) | 2026-12-15 | https://github.com/llvm/llvm-project/releases `[R]` |
| MSVC Build Tools | 14.52, LTS (14.53 in preview) | GA post 2026-11-16 | https://devblogs.microsoft.com/cppblog/msvc-build-tools-version-14-52-now-generally-available/ `[R]` |
| Visual Studio | 2026 18.13.2 | 2026-12-16 | https://learn.microsoft.com/en-us/visualstudio/releases/2026/release-notes `[R]` |
| CMake | 4.5.2 | — | https://cmake.org/download/ `[R]` |
| Ninja | 1.13.2 | 2025-11-20 | https://github.com/ninja-build/ninja/releases `[R]` |
| vcpkg | tool 2026-11-30; registry tag 2026.10.16 | — | https://github.com/microsoft/vcpkg/releases `[R]` |
| Conan | 2.36.0 | 2026-12-21 | https://github.com/conan-io/conan/releases `[R]` |

MSVC cadence `[R]`: one release every six months (May and November) with 9 months of support. An LTS release gets 3 years. Source: https://devblogs.microsoft.com/cppblog/new-release-cadence-and-support-lifecycle-for-msvc-build-tools . Release 14.52 became an LTS outside that schedule, and Microsoft says a lifecycle update will follow (14.52 post above).

What users get by default:

- Ubuntu 26.04 LTS defaults to GCC 15.2 and LLVM 21. GCC 16 is packaged but not default `[R]`: https://ubuntu.com/blog/from-jammy-to-resolute-how-ubuntus-toolchains-have-evolved , https://www.linuxcapable.com/how-to-install-gcc-compiler-on-ubuntu-22-04-lts
- The GitHub `ubuntu-26.04` runner has GCC 13.4/14.3/15.2, Clang 20/21/22.1.2, CMake 4.5.1 and Ninja 1.13.2. It has **no GCC 16** `[R]`: https://raw.githubusercontent.com/actions/runner-images/main/images/ubuntu/Ubuntu2604-Readme.md
- The GitHub `windows-2025-vs2026` runner has VS 2026 18.13 and CMake 4.5.0 `[R]`: https://raw.githubusercontent.com/actions/runner-images/main/images/windows/Windows2025-VS2026-Readme.md
- The Docker image `gcc:16.2.0` exists `[R]` (Docker Hub tag API).
- Debian 13 and RHEL 10 defaults: not verified.

### 1.2 First version with each C++23 feature

Sources `[R]`: https://gcc.gnu.org/projects/cxx-status.html , https://clang.llvm.org/cxx_status.html , https://learn.microsoft.com/en-us/cpp/overview/visual-cpp-language-conformance , https://en.cppreference.com/w/cpp/compiler_support/23.html , https://libcxx.llvm.org/Status/Cxx23.html

MSVC 19.xx is toolset 14.(xx): 19.44 = 14.44 = VS 2022 17.14; 19.51 and 19.52 = VS 2026.

| Feature | GCC / libstdc++ | Clang (compiler) | libc++ | MSVC |
|---|---|---|---|---|
| Deducing this (P0847) | 14 | 18 | n/a | VS 2022 17.13 per Microsoft |
| `if consteval` | 12 | 14 | n/a | 17.14 |
| `static operator()` | 13 | 16 | n/a | 17.14 |
| Relaxed `constexpr` (P2448) | 13 | 19 | n/a | 14.51 |
| `consteval` propagates up (P2564) | 14 | not checked | n/a | 14.52 |
| `[[assume]]` | 13 | 19 | n/a | 14.51 |
| `std::expected` | 12 | n/a | 16 | 19.33 |
| `std::print` | 14 | n/a | 18 | 19.37 |
| `std::generator` | 14 | n/a | **none** | 19.43 |
| `std::move_only_function` | 12 | n/a | **none** | 19.32 |
| `<stacktrace>` | 12 partial, 14 | n/a | **none** | 19.34 |
| `std::flat_map` | 15 | n/a | 20 | 19.51 |
| `std::mdspan` | **16** | n/a | 18 | 19.39 |
| `std::start_lifetime_as` | 16 | n/a | none | 19.51 |
| `constexpr <cmath>` | partial | n/a | in progress | 19.52, opt-in `/Zc:cmath` |
| `import std` | 15 | n/a | 17 partial, 19 complete | 19.35 partial, 19.36 |
| Named modules | 11, **still "experimental"**, needs `-fmodules` | 15; the page still marks some module papers partial | n/a | VS 2019 16.8 |

Local observations `[C]`:

- **Clang 18 with libstdc++ 13 has no usable `std::expected`.** Including `<expected>` and naming `std::expected` gives `use of undeclared identifier 'std'`. The version of Clang alone does not decide library features; the paired standard library does.
- MSVC 14.44 rejects deducing this under `/std:c++20`: `error C7673: explicit object member functions requires at least '/std:c++23preview'`. It accepts it under `/std:c++latest`, yet leaves `__cpp_explicit_this_parameter` undefined. Do not gate on that macro alone.
- libstdc++ 16.1 defines the feature macros for `expected`, `generator`, `print`, `flat_map`, `mdspan`, `stacktrace`, `move_only_function`. MSVC STL 14.44 lacks `flat_map` only, of that list.

VS 2022 (14.44) offers C++23 only through `/std:c++23preview` or `/std:c++latest`. Microsoft states preview features "may not be ABI compatible across releases" `[R]`: https://learn.microsoft.com/en-us/cpp/build/reference/std-specify-language-standard-version

### 1.3 Recommended toolchain tiers `[I]`, from the tables above

| Tier | GCC | Clang | MSVC | CMake |
|---|---|---|---|---|
| Reference (all CI gates) | 15 | 21–22 with libstdc++ 15 | 14.52, `/std:c++23` | 4.5 |
| Floor (must build) | 14 | 20 with libstdc++ 14+ | 14.52 | 3.28 |
| Best effort | — | Clang with libc++ | 14.44, `/std:c++latest` | — |
| Forward lane | 16.2 with `-std=c++26 -freflection` | trunk | 14.53 preview | 4.5 |

The floor versions were not compiled here; GCC 14, GCC 15 and MSVC 14.52 are not on this machine. libc++ is second tier because `move_only_function`, `generator` and `stacktrace` are missing.

**Consequence for this machine.** Its MSVC (14.44) is one LTS behind the recommended floor, and its WSL GCC (13.3) lacks deducing this `[C]`. A container with GCC 15/16 and an MSVC 14.52 install are prerequisites for real work.

### 1.4 C++23 subset

| Use | Use behind a framework alias | Avoid in public headers |
|---|---|---|
| `expected`, deducing this, `if consteval`, static call operators, `source_location`, `jthread`/`stop_token`, `span`, `string_view`, concepts, coroutines | `move_only_function` (no libc++), `stacktrace` (extra link library on GCC, no libc++), `print` | `import std`, `mdspan` (GCC 16), `flat_map` (GCC 15), `start_lifetime_as`, `constexpr <cmath>`, `generator` (no libc++), header units |

---

## 2. Modules

**Verdict: ship headers as the source of truth, plus an optional named-module wrapper that re-exports them. Do not build the framework itself out of modules. Do not require `import std`.**

### 2.1 Evidence

| Area | State | Source |
|---|---|---|
| CMake named modules | Since 3.28. MSVC 14.34+, Clang 16+, GCC 14+; Ninja 1.11+ or VS generators. Header units unsupported. VS generators cannot export or install module information. | https://cmake.org/cmake/help/latest/manual/cmake-cxxmodules.7.html `[R]` |
| CMake `import std` | "now available for all C++ 20 and later code with CXX_SCAN_FOR_MODULES enabled" in **4.5**. Ninja generators only. The manual warns that Ubuntu before 26.04 ships broken `libstdc++.modules.json`. In 4.3 it still needed an experimental opt-in. | https://cmake.org/cmake/help/latest/release/4.5.html `[R]`; 4.3 gating: https://wrocpp.github.io/posts/modules-2026/ `[R]` |
| clangd | "supports C++20 modules experimentally", behind `--experimental-modules-support`. Open issue #2569: find-references and project rename do not work across modules. | https://clangd.llvm.org/features , https://github.com/clangd/clangd/issues/2569 `[R]` |
| Visual Studio IntelliSense | Labelled "currently experimental" in VS 2026 (April 2026 report; not rechecked on 18.13) | https://mropert.github.io/2026/04/13/modules_in_2026/ `[R]` |
| ccache | "does currently not support standard C++20 modules" | https://ccache.dev/manual/latest.html `[R]` |
| sccache | Partial: Clang only. GCC and MSVC module compilations bypass the cache. | https://github.com/mozilla/sccache (README) `[R]` |
| GCC | "still experimental". Missing pieces include the private module fragment. | https://gcc.gnu.org/gcc-16/changes.html , https://gcc.gnu.org/onlinedocs/gcc/C_002b_002b-Modules.html `[R]` |
| MSVC | 14.52 "greatly improves the reliability of C++ modules". The November preview still fixes module ICEs and a lost inline-variable export (LNK2001). | 14.52 post; https://devblogs.microsoft.com/cppblog/msvc-build-tools-preview-updates-november-2026/ `[R]` |
| Library adoption | 269 of 2,700 tracked projects, about 10%, at 2026-12-09 | https://arewemodulesyet.org/ `[R]` |
| vcpkg | No official statement on module packaging found | not found |

### 2.2 What was tried here `[C]`

A 6-line header library `kit.hpp` with a wrapper `kit.cppm` (`export namespace kit { using kit::widget; … }`).

| Consumer | GCC 16.1 | Clang 21.1.8 + MSVC STL | MSVC 14.44 |
|---|---|---|---|
| `#include <vector>` then `import kit;` | works | works | works |
| `import kit;` then `#include <vector>` | **fails**: redefinition errors | works | works |
| `import kit;` then the library's own header | **fails**: same | works | works |
| A macro from the library after `import kit;` | **fails**: not declared | **fails** | **fails** |

- `import std;` works on GCC 16.1 with `--compile-std-module`; a `std::cout` program ran. The full build took 17 s wall, including the std module.
- On MSVC 14.44, `import std;` with `std::println` failed to link: LNK2019 on inline static data (`_General_precision_tables_2`). `import std;` followed by `#include <vector>` gave redefinition errors. Microsoft documents that mix as unsupported `[R]`: https://learn.microsoft.com/en-us/cpp/cpp/tutorial-import-stl-named-module
- Dual shipping works. CMake 3.28.1, Ninja and MSVC 14.44 built one library with `FILE_SET HEADERS` and `FILE_SET CXX_MODULES`, used by one importing and one including translation unit in the same executable. `cmake --install` wrote the header, the `.cppm` and the module metadata.

### 2.3 Design consequences

1. **Macros do not cross `import`.** Any annotation macro needs a small header (`#include <fw/annotations.hpp>`) even for module users.
2. Use the "export using" wrapper style. The Clang manual describes it as ABI-compatible with the headers. Its "ABI-breaking style" forces a consumer to choose one form `[R]`: https://clang.llvm.org/docs/StandardCPlusPlusModules.html
3. Document "includes first, imports last".
4. Revisit when clangd drops the experimental label **and** ccache supports modules. Agents depend on both: fast rebuilds, and reliable find-references.

---

## 3. C++26 and the reflection question

### 3.1 Status of the standard

- WG21 finished C++26 in March 2026 (114 for, 12 against, 3 abstaining) `[R]`.
- The first DIS ballot, closed 13 October 2026, **was not approved**. Five national bodies raised contracts concerns for the first time and voted Disapprove `[R]`.
- WG21 kept contracts, adopted the "always-enforced label" extension (P4451R2) and voted to reship on 21 November 2026 (111/9/8). A second DIS ballot is anticipated. Publication is "anticipated … in the near future", with no date `[R]`.
- Sources: https://herbsutter.com/ (November 2026 trip report), https://en.wikipedia.org/wiki/C%2B%2B26
- Reflection was not the contested part. One reflection fix was adopted (P4466R2, consistency with modules).

### 3.2 Who ships what

| Feature | GCC | Clang upstream | MSVC |
|---|---|---|---|
| Reflection P2996 | **16**, `-std=c++26 -freflection` (partial; more in 17) | No | No entry found |
| Annotations P3394 | 16 | No | No entry found |
| Parameter reflection P3096 | 16 | No | No entry found |
| Expansion statements P1306 | 16 | 23, partial | No entry found |
| Contracts P2900 | 16 | No | No entry found |
| Hardened library P3471 | 15, partial | own hardening modes; status row blank | 19.44, partial |
| `std::execution` P2300, `task` P3552 | none | none | none |
| `function_ref` | 16 | libc++ 24 | none |

Sources `[R]`: https://gcc.gnu.org/projects/cxx-status.html , https://clang.llvm.org/cxx_status.html , https://libcxx.llvm.org/Status/Cxx26.html , https://en.cppreference.com/w/cpp/compiler_support/26.html

- Clang outlook: one downstream project's tracker (5 December 2026) says Clang 24 will at most add the option, and usable support is "more likely to arrive in Clang 25" `[R]`: https://github.com/clice-io/clice/issues/1205 . That is a third party, not an LLVM commitment. The Bloomberg fork is still active: https://github.com/bloomberg/clang-p2996
- MSVC outlook: no public support and no ETA found. An April 2026 vendor blog says the same `[R]`: https://www.wholetomato.com/blog/cpp26-reflection-large-codebases . **Not found: any Microsoft statement.**
- `[I]` LLVM 23.1.0 appeared in August 2026, so Clang 25 falls around August–September 2027. Reflection on all three compilers before 2028 would be a surprise.

### 3.3 Can the framework start on C++23 and swap to reflection later? Tested.

The prototype has four parts:

1. Application headers use macros `FW_COMPONENT` and `FW_GET("/orders/{id}")`.
2. The macros have three expansions: nothing in a normal build; `[[clang::annotate(…)]]` for the scanner; `[[=fw::get(…)]]` under reflection.
3. The framework reads only a trait, `fw::meta<T>` (constructor dependencies and routes).
4. A 40-line script produced `fw::meta<T>` from Clang's AST. Under GCC 16.1 the primary template derived it by reflection.

Result `[C]`: **the same `app.hpp`, byte for byte, gave the same output on six configurations** — generated metadata on GCC 16.1 (C++23), Clang 21 (C++23), MSVC 14.44 (C++20), GCC 13.3 (C++20) and Clang 18 (C++20), and reflection on GCC 16.1 (C++26).

```cpp
// COMPILED on all six configurations
class FW_COMPONENT OrderController {
  OrderRepository& r_;
public:
  explicit OrderController(OrderRepository& r) : r_(r) {}
  FW_GET("/orders/{id}") std::string find(int id) { return r_.load(id); }
};
```

```cpp
// COMPILED, GCC 16.1 -std=c++26 -freflection : the reflection backend's core
consteval std::meta::info deps_tuple(std::meta::info t) {
  std::vector<std::meta::info> v;
  for (auto p : std::meta::parameters_of(pick_ctor(t))) v.push_back(std::meta::type_of(p));
  return std::meta::substitute(^^std::tuple, v);
}
template<class T> struct meta { using deps = [: deps_tuple(^^T) :]; /* routes() likewise */ };
```

### 3.4 How real is it? The limits

| Limit | Evidence | Consequence |
|---|---|---|
| Raw annotations break other compilers. `[[=x]]` is a hard error on Clang 21 and MSVC 14.44; GCC in C++23 mode only warns. | `[C]` | User code must go through macros until every supported compiler has reflection. "No change to user code" holds only for the macro spelling. |
| Vendor attributes are not an alternative. `[[fw::get("/x")]]` is ignored with a warning on all three, and Clang 21 does not keep it in the AST. | `[C]` | Neither a Clang-based generator nor reflection can read them. |
| **No discovery across translation units.** Counting annotated types in a namespace gave 3, and 4 once a further type was declared in the same TU. | `[C]` | Reflection does not replace component scanning. A build step, or an explicit list, still names the components. |
| **No proxies.** P2996 synthesises "simple struct and union types" and calls this "not nearly as powerful as generalized code injection". | `[R]` https://isocpp.org/files/papers/P2996R13.html | AOP still needs wrappers or a generator. |
| Annotation values must have structural type. | `[R]` https://isocpp.org/files/papers/P3394R4.html | No `std::string` in annotations; use a fixed-size string type. |
| Compile time. The `-freflection` flag alone makes reflection-free code up to 2.578x costlier per type on 16.1 and 1.264x on 16.2. | `[R]` https://arxiv.org/abs/2611.30250 | Reflection must stay optional and concentrated in few TUs. |
| Rough edges. A direct expansion-statement loop over members, in a non-template function, was rejected on 16.1 ("consteval-only expressions are only allowed…"). An `index_sequence` rewrite worked. | `[C]` | Expect workarounds per compiler version. |

**Assessment.**

- Reflection can credibly replace the *per-type* half of the generator: constructor dependencies, configuration binding, JSON mapping, route tables of one class.
- It cannot replace the *whole-program* half: which components exist, and proxies.
- So "a reflection backend later" is honest. "Reflection will remove the generator" is not.
- Recommended promise: the annotation macros and `fw::meta<T>` are the stable contract, and the provider of `fw::meta<T>` is replaceable. Keep a GCC 16 CI lane from day one that builds the samples with the reflection provider. Without that lane the claim decays.

---

## 4. Wiring, binding, routing and repositories without reflection

### 4.1 Comparison

| Option | Diagnostics | Compile time | IDE / clangd | Debugging | Agent friendliness | Main failure mode |
|---|---|---|---|---|---|---|
| **A. Explicit composition code** | Best: ordinary "no matching constructor" | Best (section 4.2) | Full | Plain stack frames | High: visible, greppable, compiler-checked | Boilerplate; drift between lists |
| **B. `constexpr` descriptors** (`fw::meta<T>` by hand) | Good with `static_assert` | Poor if a container template consumes all of them at once | Full | Template frames | Good; a second place to update | Descriptor and constructor disagree |
| **C. Constructor inference** (Boost.DI style) | Fair; note chains | Poor at scale | Full | Template frames | Good to write, hard to inspect | Dependency list is not available as data; no graph output |
| **D. Self-registration macros** | Poor: missing component appears only at run time | Good | Macros hide code | Runs before `main` | **Bad**: silent failure | Linker drops the object; static initialisation order |
| **E. Aggregate reflection** (PFR style) | Fair | Fair | Full | Fair | Good | Data only: no constructors, methods or annotations |
| **F. Clang-based generator** | Good if it reports file and line | Good, if it emits form A | Generated files must exist before indexing | Generated code is readable | High, if the output is plain and stable | Extra tool; must parse all user code |
| **G. Schema first** (OpenAPI, protobuf, SQL) | Good | Good | Same as F | Good | Very high: the contract is a small text file | Covers edges only, not wiring |
| **H. C++26 reflection** | Good on GCC 16 | Worst measured here | Not checked | Fair | Good | One compiler |

### 4.2 Compile-time measurement `[C]`

Synthetic application with N components, each with one or two constructor dependencies and one route. One translation unit, `-c`, no optimisation flag, best of 3, Windows. Absolute values are noisy. The prototype containers are not optimised.

| Form | N=50 GCC 16.1 | N=50 Clang 21 | N=200 GCC 16.1 | N=200 Clang 21 | N=1000 GCC 16.1 | N=1000 Clang 21 |
|---|---|---|---|---|---|---|
| Framework header, empty `main` | 742 ms | 1148 ms | — | — | — | — |
| **A: plain struct of members + route array** | 1376 ms | 1190 ms | **1769 ms** | **1439 ms** | 4977 ms | 1914 ms |
| C: constructor inference | 1494 ms | 1929 ms | 8240 ms | 15834 ms | — | — |
| B: descriptors + `context<Cs...>` | 2910 ms | 2815 ms | 14302 ms | 19765 ms | — | — |
| H: reflection provider + `context<Cs...>` | 6406 ms | — | stopped after several minutes without a result | — | — | — |

MSVC 14.44, including about 2.3 s of environment setup per run: framework header alone 2.9 s, form A at N=200 3.2 s, form B at N=50 4.9 s.

**This is the most useful finding for the design.** The cost comes from one template that knows every component. Plain code scales; a variadic container does not. A generator should emit *plain composition code*, not metadata for templates to digest.

```cpp
// COMPILED (N = 50, 200, 1000): the target form
struct app {
  a::C0 c0;
  a::C1 c1{c0};
  a::C2 c2{c1, c0};      // declaration order = construction order; destruction is the reverse
};
constexpr std::array<route_row, 1> routes{{
  {"/p1", [](void* s, int x) { return static_cast<app*>(s)->c1.f(x); }},
}};
```

### 4.3 Self-registration really does vanish `[C]`

A file whose only content is `static registrar r{"OrderController"};`, placed in a static library:

| Link form | MinGW GCC 16.1 | Linux GCC 13.3 | MSVC 14.44 |
|---|---|---|---|
| Static library | **registered=0** | **registered=0** | **registered=0** |
| Object file directly | 1 | not run | not run |
| `--whole-archive` or `/WHOLEARCHIVE` | 1 | not run | 1 |

No compiler or linker reported anything. CMake can force inclusion with `$<LINK_LIBRARY:WHOLE_ARCHIVE,lib>` since 3.24 `[R]`: https://cmake.org/cmake/help/latest/manual/cmake-generator-expressions.7.html . An `OBJECT` library also avoids the archive step. **Rule: the framework must never depend on static self-registration.** Starters expose a named function that the composition code calls; the missing symbol then becomes a link error.

### 4.4 Aggregate reflection limits

Boost.PFR recommends "SimpleAggregate" types: no base classes, `const` fields, references or C arrays. Field names need C++20 `[R]`: https://www.boost.org/doc/libs/latest/doc/html/boost_pfr/limitations_and_configuration.html . Its configuration already has `BOOST_PFR_USE_CPP26_REFLECTION`, so the "swap the backend later" pattern has a precedent. Fit: configuration structs and DTOs. It cannot attach a name, default description or validation rule to a field. That needs a separate `constexpr` field table, a generator or C++26 annotations.

### 4.5 Generators: precedents and hazards

- **Qt moc.** Qt argues for generation because templates cannot give introspection and name-based access, and because any standard compiler can build the output `[R]`: https://doc.qt.io/qt-6/why-moc.html
- **Unreal Header Tool.** The build tool runs it over annotated headers, then compiles the results `[R]`: https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-header-tool-for-unreal-engine
- **protobuf, OpenAPI, SQL compilers.** Same pattern with a schema as input `[I]`.

Hazards met while building the 40-line generator `[C]`:

1. **Type spelling.** Clang printed `Clock &`, not `shop::Clock &`; the first output did not compile. A real tool must print fully qualified names.
2. **Output size.** An unfiltered JSON AST for a 15-line header was 452 MB, because it contains the standard library. Use LibTooling or libclang with matchers, not JSON dumps.
3. **Tool size.** `libclang.dll` 21.1.8 is 81 MB and `clang-tidy.exe` 56 MB. The generator needs its own distribution channel (vcpkg host tool or release binary).
4. **Speed.** One filtered run took about 1.1 s. Large projects need per-header caching.
5. `[I]` The generator parses with Clang, even when GCC or MSVC builds the product. Code that Clang rejects breaks generation. Restrict scanning to declared component headers.
6. `[I]` Chicken-and-egg: headers must parse before generated files exist. Scan mode must tolerate that, so generated code belongs in separate `.cpp`/`.hpp` files that application headers never include.

### 4.6 Constructor inference is a useful fallback `[C]`

```cpp
// COMPILED on GCC 16.1, Clang 21, MSVC 14.44 with C++20 (abridged)
template<class Ctx, class Self> struct resolver { Ctx* c;
  template<class T> requires (!std::same_as<std::remove_cv_t<T>, Self>)
  operator T&() const {
    static_assert(Ctx::template has<std::remove_cv_t<T>>,
                  "fw: dependency T of component Self is not in this context");
    return c->template get<std::remove_cv_t<T>>();
  } };
// count arguments until is_constructible_v<C, resolver...> is true, then construct
```

It needs no macro and no generator. It suits tests and small programs. It gives no dependency graph as data, so an actuator-style "beans" view cannot be built from it.

### 4.7 Recommendation

**One target form, three ways to reach it.**

1. **Ground truth: explicit composition code (A).** Plain structs, plain constructor calls, a plain route table. The framework runtime consumes only this. No global state, no static registration.
2. **Default experience: a Clang-based generator (F) that emits exactly that form** from annotation macros, together with configuration binders, JSON mappers and a machine-readable component graph (JSON). Output is readable and deterministic, carries file and line of origin, and is safe to commit.
3. **Later: C++26 reflection (H) as provider for the per-type parts**, behind `fw::meta<T>`.
4. **Edges: schema first (G)** for OpenAPI, protobuf and SQL where a contract exists.

**Strongest rival: A alone, with no generator.** Its case is good:

- The usual objection to composition code is typing effort. Coding agents remove most of that cost.
- It removes a large tool dependency, the scan step, and a class of "generated file is stale" faults.
- It has the best diagnostics and compile time measured here.

The generator still wins for the stated goal `[I]`, for three reasons. Declarative routes, configuration metadata and repositories are the Spring experience itself. A route's path, parameters, validation and documentation stay in one place instead of three. And the component graph becomes data that an agent can query. **Because both use the same form, the project can build A first, ship it, and add F without a redesign.** That ordering is the main risk control.

---

## 5. AOP without proxies

| Mechanism | How | Limits |
|---|---|---|
| Higher-order wrapper | `transactional<attr>(tx, [&]{ … })` | Visible at the call site; not declarative on the signature |
| Decorator over an interface | `struct tx_orders : orders { … }` | One class per interface; ideal generator output |
| Deducing-this mixin | `self.in_tx([&]{ … })` from a base with no CRTP parameter | Needs GCC 14, Clang 18, MSVC C++23 mode |
| Policy pipeline | Route table row holds `logged, timed, transactional` as types | Only at framework-called boundaries: HTTP, messaging, scheduled jobs |
| Generated wrapper | Generator reads `FW_TRANSACTIONAL(...)` and emits the decorator | Depends on section 4 |

Spring's proxy has a well-known trap: self-invocation skips the advice. Explicit wrappers make the boundary visible, which is an advantage to state openly `[I]`.

**Declarative transaction.** One attribute value, one RAII scope, one wrapper that handles both plain and coroutine functions. `[C]` on GCC 16.1, Clang 21 and MSVC 14.44: commit on success, rollback on `unexpected`, rollback on a thrown exception, for sync and `task<T>`.

```cpp
// COMPILED (abridged; full test covered success, unexpected and throw paths)
template<class T> bool ok(const T&) { return true; }
template<class T, class E> bool ok(const std::expected<T, E>& e) { return e.has_value(); }

template<tx_attr A, class F>                      // coroutine form
auto transactional(tx_manager& m, F f) -> std::invoke_result_t<F&> {
  tx_scope s{m, A};                               // begin; destructor rolls back unless committed
  auto r = co_await f();
  if (ok(r)) s.commit();
  co_return r;
}
```

Rules from the exercise:

1. **An `unexpected` result must roll back.** A wrapper that looks only at exceptions commits failed work silently.
2. **The coroutine wrapper takes the callable by value.** By reference it dangles (section 6.2).
3. `[I]` A real database rollback is itself asynchronous, and destructors cannot `co_await`. The production wrapper needs an explicit `co_await rollback()` on every path, with the destructor only marking the connection as broken.
4. `[I]` The transaction handle should be a parameter or part of an explicit context, not a `thread_local`.

---

## 6. Coroutines for servers

### 6.1 The standard gap

C++23 has coroutine machinery and `std::generator`, but no `std::task`, no executor and no async I/O. `std::execution::task` (P3552) is in the C++26 text, and no major standard library lists an implementation (section 3.2). NVIDIA `stdexec` supports GCC 12+, Clang 16+ and MSVC 14.43+, but its README says it "is experimental and tracks an evolving standard. APIs may change without notice" `[R]`: https://github.com/NVIDIA/stdexec

**Recommendation.** Own a small `fw::task<T>`, shaped like P3552: lazy start, scheduler affinity by default, stop token and allocator from an environment `[R]` https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2025/p3552r3.html . Hide the I/O engine behind it. Do not expose `stdexec` types in public signatures yet.

### 6.2 Lifetime hazards, reproduced `[C]`

```cpp
task<int> len(const std::string& s) { co_return (int)s.size(); }
task<int> make() { return len(std::string(100, 'x')); }          // reference dies before first resume
task<int> lam()  { std::string s; auto l = [s]() -> task<int> { co_return (int)s.size(); };
                   return l(); }                                  // closure dies; captures live in it
```

| Detector | Result |
|---|---|
| GCC 13.3 `-Wall -Wextra`, Clang 18 `-Wall -Wextra` | **No warning for either bug** |
| AddressSanitizer (run time) | Both: `stack-use-after-return` |
| clang-tidy 21 `cppcoreguidelines-avoid-reference-coroutine-parameters`, `…-avoid-capturing-lambda-coroutines` | Both reported |
| Clang 21 with `[[clang::coro_return_type]] [[clang::coro_lifetimebound]]` on `task` | **Both rejected at compile time** (non-coroutine returning a task), plus `-Wreturn-stack-address` |

Put those attributes on `fw::task` from the first commit, and run a Clang build in CI even for GCC or MSVC products.

The C++ Core Guidelines cover the same ground: CP.51 (no capturing lambda coroutines), CP.52 (no locks across suspension points), CP.53 (no reference parameters) `[R]`: https://isocpp.github.io/CppCoreGuidelines/CppCoreGuidelines . Seastar documents a C++23 fix: `this auto` as the first lambda parameter copies the captures into the frame `[R]`: https://docs.seastar.io/master/tutorial.html

### 6.3 Allocation `[C]`

A three-level `task<int>` chain, counting `operator new`:

| Build | Frames allocated | Bytes |
|---|---|---|
| GCC 16.1 `-O0`, `-O2`, `-O3` | 3 | 200 |
| Clang 21 `-O2` | 2 | 136 |
| MSVC 14.44 `/O2` | 3 | 816 |

Budget one allocation per coroutine call. Elision is not dependable outside Clang. Clang offers `[[clang::coro_await_elidable]]` for more aggressive elision `[R]`: https://clang.llvm.org/docs/AttributeReference.html . Use a per-request arena through the promise's `operator new`, and keep hot leaf functions as plain functions.

### 6.4 Cancellation and structured concurrency

- P3552 semantics `[R]`: stop requests flow down through the stop token. A child that completes as "stopped" ends the awaiting coroutine without resuming it.
- `std::stop_token` is C++20 and enough for a first version `[I]`.
- Policy `[I]`: no detached tasks. Every background task belongs to a scope owned by a component. Shutdown requests stop, then awaits the scope with a deadline. That is the counterpart of Spring's graceful shutdown. C++26 has `counting_scope` (P3149), with no libc++ implementation listed (https://libcxx.llvm.org/Status/Cxx26.html `[R]`).

### 6.5 Thread-per-core or work-stealing

| | Thread-per-core | Work-stealing pool |
|---|---|---|
| For | No sharing between cores, cache locality. Datadog cites research with tail-latency gains up to 71% | Uneven load does not leave cores idle; familiar model |
| Against | One long task stalls everything on that core. Seastar flags stalls above about 20 ms and uses a 500 µs task quota | Tasks migrate between threads, so state must be thread-safe |
| Source | https://www.datadoghq.com/blog/engineering/introducing-glommio/ , Seastar tutorial above | https://without.boats/blog/thread-per-core/ |

No benchmark comparing the two on one C++ server workload was found. Recommendation `[I]`: **one event loop per core, a request stays on its loop, plus a separate bounded pool for blocking work** (JDBC-style drivers, file I/O, CPU-heavy tasks). This gives most of the locality benefit without forcing users to shard their data. Do not adopt a fully shared-nothing model: it would leak into every user API.

### 6.6 Context propagation (ThreadLocal, MDC, security context)

`thread_local` is wrong across `co_await` when a coroutine can resume elsewhere or interleave with others on one thread. The OpenTelemetry C++ maintainers say the active-span concept "is not recommended for asynchronous code" because it "relies on thread-local context" `[R]`: https://github.com/open-telemetry/opentelemetry-cpp/discussions/2588

Recommended design `[I]`:

1. An explicit `request_context` (trace id, principal, deadline, stop token, log fields), immutable and cheap to copy.
2. `fw::task` promises hold a pointer to it. Awaiting a child task passes the pointer down, and `co_await fw::current_context()` reads it.
3. Resume hooks mirror it into a `thread_local` only while the coroutine runs, so third-party logging still works.
4. The transaction handle is **not** in this ambient context. Hidden transactions are the hardest Spring behaviour to debug.

### 6.7 Debugging

The Clang documentation says the experience "can still be challenging". Normal stacks miss logical callers. LLDB 21+ and GDB scripts add async back traces by following a promise member named `continuation` `[R]`: https://clang.llvm.org/docs/DebuggingCoroutines.html . Name the member `continuation` so those scripts work, and ship the scripts.

---

## 7. Errors: exceptions or `std::expected`

Benchmark `[C]`: five nested non-inlined calls, 2 million iterations per thread, nanoseconds per operation.

| Failure rate | Threads | GCC 13.3 `-O2` throw | GCC expected | MSVC 14.44 `/O2` throw | MSVC expected |
|---|---|---|---|---|---|
| 0% | 1 | 7.8 | 10.0 | 7.6 | 10.8 |
| 0.1% | 1 | 21.4 | 13.3 | 11.8 | 11.4 |
| 1% | 1 | 98.4 | 11.0 | 93.4 | 11.0 |
| 10% | 1 | 596.9 | 11.2 | 660.8 | 13.0 |
| 10% | 8 | 1021.1 | 18.0 | 1570.8 | 25.0 |

- That is roughly 6 to 9 µs per throw here. One thrown 404 is irrelevant next to a database call. A flood of invalid requests that throw is not.
- P2544R0 (2022) reports severe multi-thread collapse: at 10% failures, 19 ms becomes 247 ms on 12 threads. It also reports `expected` more than four times slower than exceptions in a deep-recursion test `[R]`: https://isocpp.org/files/papers/P2544R0.html
- The collapse was much milder here on GCC 13.3 with glibc 2.39: 1.7x from 1 to 8 threads. **Older advice about exception scaling should not be copied without re-measuring.**
- The Core Guidelines still recommend exceptions for "can't perform its assigned task" (E.2) `[R]`.
- No 2025–2026 benchmark from another source was found.

| Situation | Mechanism |
|---|---|
| Startup, configuration, wiring | Exception with a full diagnostic; the process exits |
| Not found, validation, conflict, denied | `std::expected<T, fw::error>` in service, repository and handler signatures |
| Lost connection, bug, broken invariant | Exception |
| Framework edge (HTTP, messaging) | One translator: `error` and exceptions both become RFC 9457 problem responses |
| Third-party code that throws | Allowed; the edge and the transaction wrapper handle it |

Cost of this choice: C++23 has no propagation operator like Rust's `?`. Code uses monadic calls (`and_then`), or `co_await` on an `expected` inside `fw::task`. The second form reads best and is worth a prototype `[I]`. Support `-fno-exceptions` only as a non-goal: the standard library and most drivers throw `[I]`.

---

## 8. Build and distribution

### 8.1 Spring concepts mapped

| Spring | Here | Notes |
|---|---|---|
| Starter | A vcpkg port, or a feature of one, that brings a CMake target `fw::starter_web` and its dependencies | Features add optional parts |
| BOM / parent POM | A **git registry with its own baseline** | A baseline sets minimum versions for the whole graph. vcpkg "selects the lowest version that matches all constraints" `[R]` https://learn.microsoft.com/en-us/vcpkg/users/versioning |
| Dependency override | `overrides` | Honoured only in the top-level manifest `[R]` |
| Initializr | CMake preset plus template generator | — |

**A real difference from Maven** `[R]`: baselines and registry settings are ignored in ports consumed as dependencies (same page). The framework cannot impose its BOM transitively. Each application must name the registry baseline in its own `vcpkg-configuration.json`. The project template and a `doctor` command must check it.

Conan 2 is a viable second channel. Start with vcpkg only, plus plain `find_package`/`FetchContent` for people without either `[I]`.

### 8.2 CMake

- `target_sources(... FILE_SET HEADERS ...)` for headers, a second `FILE_SET CXX_MODULES` for the wrapper, `install(EXPORT ... CXX_MODULES_DIRECTORY ...)`. Verified on CMake 3.28.1 `[C]`.
- `CMakePresets.json` as the one entry point: `dev`, `asan`, `tsan`, `release-hardened`, `reflection-gcc16`. One named command per task helps agents most.
- CPS package descriptions can be imported and exported since CMake 4.3; `install(SBOM)` arrived in 4.5 `[R]`: https://cmake.org/cmake/help/latest/release/4.3.html , https://cmake.org/cmake/help/latest/release/4.5.html

### 8.3 ABI policy: source only

- MSVC binaries are compatible across VS 2015–2026, provided the linker is at least as new as the newest input. `/GL` and `/LTCG` objects are not `[R]`: https://learn.microsoft.com/en-us/cpp/porting/binary-compat-2015-2017
- GCC 16 changed the layout of `std::variant` in C++17 mode and of several C++20 components `[R]`: https://gcc.gnu.org/gcc-16/changes.html
- Abseil's precedent: "the ABI is subject to change without notice", even in patch releases `[R]`: https://abseil.io/about/compatibility
- vcpkg builds from source and keys its binary cache on an ABI hash that includes the compiler version `[R]`: https://learn.microsoft.com/en-us/vcpkg/reference/binarycaching

Policy: promise API stability by semantic version, never ABI. Static linking by default. For plugins, define a small `extern "C"` boundary later.

### 8.4 Compile-time control

1. Emit plain code, not container templates (section 4.2). This is the largest lever measured.
2. Keep vendor headers (HTTP engine, JSON, database drivers) out of public headers.
3. Precompiled headers over modules for now. For the reflection header on GCC 16.1, a precompiled header took 74 ms, plain includes 181 ms and modules 397 ms `[R]`: https://wrocpp.github.io/posts/modules-2026/
4. ccache or sccache on by default in presets. This works only with modules off (section 2.1).
5. A CI budget: fail when the reference sample's clean or incremental build grows by more than an agreed percentage.

### 8.5 Reproducible builds

`-ffile-prefix-map=old=new` makes output independent of location `[R]`: https://gcc.gnu.org/onlinedocs/gcc/Overall-Options.html . `SOURCE_DATE_EPOCH` standardises timestamps `[R]`: https://reproducible-builds.org/docs/source-date-epoch/ . The generator must write sorted output with no dates or absolute paths. MSVC `/Brepro` and `/pathmap` behaviour: not verified.

---

## 9. Safety

### 9.1 What regulators say

- CISA/FBI *Product Security Bad Practices*: manufacturers "should develop **new product lines in memory safe languages**". For existing products they "should publish a memory safety roadmap by the end of 2025" `[R]`: https://www.cisa.gov/resources-tools/resources/product-security-bad-practices . The guidance is addressed to critical-infrastructure software and is voluntary `[I]`.
- NSA/CISA joint sheet, June 2025, repeats the direction `[R]`: https://www.cisa.gov/resources-tools/resources/memory-safe-languages-reducing-vulnerabilities-modern-software-development
- No newer CISA memory-safety deadline was found.
- EU Cyber Resilience Act: manufacturers' reporting duties started 11 September 2026. For open-source stewards, one article on anwalt.de citing the Commission FAQ gives 11 December 2027; other coverage says September 2026 `[R]`: https://www.anwalt.de/rechtstipps/cyber-resilience-act-reporting-for-open-source-software-stewards-11-september-2026-or-11-december-2027-282162.html . Settle the date before commercial releases.

**A new C++ server framework is exactly what this guidance advises against.** A buyer's security reviewer will ask. The specification must answer rather than avoid it.

### 9.2 Library hardening

| Library | Switch | Notes |
|---|---|---|
| libstdc++ | `-D_GLIBCXX_ASSERTIONS`, or GCC's umbrella `-fhardened` (GCC 14+) | `-D_GLIBCXX_DEBUG` changes the ABI; tests only |
| libc++ | `-D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_FAST` | "Fast" is meant for production; modes do not change the ABI: https://libcxx.llvm.org/Hardening.html |
| MSVC STL | `_MSVC_STL_HARDENING=1` and `_MSVC_STL_DESTRUCTOR_TOMBSTONES=1` | **Off by default** in VS 2022: https://learn.microsoft.com/en-us/cpp/overview/cpp-conformance-improvements . The default in 14.52 was not found |

Demonstrated `[C]`: an out-of-range `vector::operator[]` inside capacity printed `0` and continued on GCC 13.3. With `_GLIBCXX_ASSERTIONS` it aborted with a message. MSVC 14.44 with hardening on terminated before printing.

Cost evidence `[R]`: Google measured an average 0.30% impact, found over 1,000 bugs and saw a 30% lower baseline segfault rate: https://security.googleblog.com/2024/11/retrofitting-spatial-safety-to-hundreds.html

This covers spatial errors only. Use-after-free, data races and coroutine lifetimes remain.

### 9.3 Compiler and link flags

The OpenSSF guide (dated 2026-08-20) recommends `[R]`: https://best.openssf.org/Compiler-Hardening-Guides/Compiler-Options-Hardening-Guide-for-C-and-C++.html

```
-O2 -Wall -Wformat -Wformat=2 -Wconversion -Wimplicit-fallthrough -Werror=format-security
-U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=3 -D_GLIBCXX_ASSERTIONS
-D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_FAST
-fstrict-flex-arrays=3 -fstack-clash-protection -fstack-protector-strong
-Wl,-z,nodlopen -Wl,-z,noexecstack -Wl,-z,relro -Wl,-z,now -Wl,--as-needed -Wl,--no-copy-dt-needed-entries
```

Plus `-fcf-protection=full` on x86-64 and `-mbranch-protection=standard` on AArch64. The guide has no MSVC section. MSVC equivalents to evaluate: `/sdl /guard:cf /CETCOMPAT` `[I]`.

### 9.4 Dynamic and static checks

| Tool | Linux | Windows |
|---|---|---|
| AddressSanitizer | GCC, Clang | MSVC, clang-cl |
| UBSan, ThreadSanitizer | GCC, Clang | not offered by the MSVC compiler `[I]` |
| Fuzzing | libFuzzer | `/fsanitize=fuzzer`, "experimental" `[R]` https://learn.microsoft.com/en-us/cpp/build/reference/fsanitize |
| clang-tidy | yes | yes; the coroutine checks worked on Windows `[C]` |

Every parser that touches the network (HTTP, JSON, multipart, tokens, configuration) needs a fuzz target before release.

### 9.5 A credible answer, in order

1. Publish a memory safety roadmap for the framework itself, with dates.
2. Hardened library modes and OpenSSF flags **on** in every default preset. Opting out is a named, logged decision.
3. Public API without raw owning pointers or pointer-plus-length pairs. Coroutine lifetime attributes on `task`.
4. ASan, UBSan and TSan as merge gates; continuous fuzzing of all parsers.
5. Prefer an existing, heavily used TLS, HTTP and crypto implementation over new code. Allow components in a memory-safe language behind a C interface.
6. SBOM and signed releases from the first version.
7. **State plainly that C++ does not give memory safety by construction, and name who should not choose this framework.**

---

## 10. Input for the interrogation phase

| Question | Why it matters |
|---|---|
| Is MSVC 14.52 acceptable as the Windows floor, or must VS 2022 work? | VS 2022 has only preview C++23 with no ABI promise |
| Is a Clang-based build tool acceptable to target users? | Decides generator as default, or explicit code only |
| Is generated code committed or build-only? | Committed code helps agents and reviewers; it can go stale |
| Does "up to C++23" permit an optional C++26 lane? | Without that lane the reflection claim cannot be tested |
| Is libc++ (and so macOS) a first-class target? | Requires replacements for `move_only_function`, `stacktrace`, `generator` |
| Which answer to the memory-safety guidance does the owner endorse? | It limits which buyers are realistic |

**Biggest unverified assumptions**

- GCC 14, GCC 15 and MSVC 14.52 behaviour was read, not compiled.
- Compile-time figures come from synthetic code and an unoptimised prototype container.
- The generator prototype handled one namespace, simple constructors and no templates.
- The transaction wrapper used a fake transaction manager.

---

## 11. Reproduction

Machine: Windows 11, 12 logical processors visible in WSL. Compilers `[C]`: Clang 21.1.8 (MSVC target), MinGW-w64 GCC 16.1.0, MSVC 14.44.35207, CMake 3.28.1 with the Ninja bundled in VS 2022, WSL Ubuntu 24.04 with GCC 13.3.0 and Clang 18. Sources sit in the session scratch folder `cpp-checks` (`wire`, `infer`, `slib`, `tx`, `coro`, `mods`, `ct`, `eh`). That folder is temporary.

| Check | Command |
|---|---|
| Reflection backend | `g++ -std=c++26 -freflection -DFW_REFLECT main.cpp` |
| Scan | `clang++ -std=c++23 -DFW_SCAN -fsyntax-only -Xclang -ast-dump=json -Xclang -ast-dump-filter=shop app.hpp` |
| Generated backend | `g++ -std=c++23 main.cpp`; `clang++ -std=c++23 main.cpp`; `cl /std:c++20 /EHsc /W4 main.cpp` |
| Dropped registration | `ar rcs libctl.a ctl.o && g++ main.o -L. -lctl` gives `registered=0`; `link main.obj ctl.lib` gives the same |
| Module mixing | `g++ -std=c++23 -fmodules -DINC_AFTER a.cpp kitg.o`; `cl /std:c++latest /DINC_AFTER a.cpp kit.obj` |
| Coroutine lifetime | `g++ -std=c++20 -Wall -Wextra -fsanitize=address uaf.cpp`; `clang-tidy --checks='-*,cppcoreguidelines-avoid-capturing-lambda-coroutines,cppcoreguidelines-avoid-reference-coroutine-parameters' uaf.cpp -- -std=c++20` |
| Error benchmark | `g++ -std=c++23 -O2 eh.cpp`; `cl /EHsc /O2 /std:c++latest eh.cpp` |

A missing dependency (removing `Clock` from the context) stopped compilation on GCC, Clang and MSVC with `fw: component C needs Dep, but Dep is not in this context`. Clang's message also named both types in its first note; GCC's error line did not `[C]`.
