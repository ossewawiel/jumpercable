# 08. Toolchain, build and distribution

Status: interrogated 2026-12-24. Evidence: `research/03`. Test sources: `research/checks/`.

## 1. Supported toolchains

C++23 on all three compilers has been realistic only since November 2026, when MSVC 14.52 shipped the first `/std:c++23` that is
not a preview. D-11 is closed: user code and public headers build as C++20, and the library's own source files use C++23. The GCC, Clang
and CMake rows are still a proposal.

| Tier | GCC | Clang | MSVC | CMake |
|---|---|---|---|---|
| Reference: every gate runs | 15 | 21 or 22 with libstdc++ 15 | 14.52 (Visual Studio 2026) | 4.5 |
| Floor: must build and pass tests | 14 | 20 with libstdc++ 14 | 14.52 (Visual Studio 2026) | 3.28 |
| Best effort | | Clang with libc++, so macOS | | |
| Forward lane, optional | 16.2 with C++26 reflection | trunk | next preview | 4.5 |

The project skeleton first built and passed on GCC 14.4, GCC 15.3 and Clang 21 with libstdc++ 14 on 2026-12-24, through `scripts/lane.sh`.

**Older user code: measured 2026-12-24 on MSVC 14.44 (Visual Studio 2022).** A C++20 program compiled against a small library that was
built as preview C++23, linked and ran. The library's public header used only C++20. `std::expected` does not exist in C++20 mode, so
such headers need our own result type. This was one library and one function, so it shows that the split is possible and not that it
scales. Source: `research/checks/language-floor/`.

**Existing libraries on Windows.** Microsoft states that code built with Visual Studio 2015 or later links into a Visual Studio 2026
build. The final link must use the newest build tools involved. Objects built with `/GL` or `/LTCG` are the exception and must be rebuilt
with the same tools. Source: https://learn.microsoft.com/en-us/cpp/porting/binary-compat-2015-2017

**Platforms (D-02).** Every gate runs on native Windows and on Linux. Footprint is compared with rivals on Linux, because they are
measured there. The Windows figure is recorded and guarded against its own earlier builds.

## 2. Language rules

| ID | Rule |
|---|---|
| TL-01 | Public headers compile as C++20 on every supported compiler. Library sources use the C++23 subset in `research/03`, section 1.4, limited to what every floor compiler accepts. A CI check enforces both |
| TL-02 | Headers are the product. A named-module wrapper over them is optional, and `import std` is never required. ccache cannot cache modules, and clangd support is experimental, so modules would slow agents down today |
| TL-03 | Macros live in one small header, because a macro does not cross an `import` |
| TL-04 | Nothing registers itself from a static object. All three compilers dropped such code from a static library with no message |
| TL-05 | Nothing depends on C++26. The standard is not published: its first approval ballot failed in October 2026 |
| TL-06 | No template takes the full list of components. At 200 components that shape compiled 5 to 14 times slower than plain code |

## 3. Wiring: what was measured

All rows describe one generated program with 200 components in one file, without optimisation, best of three runs on the owner's
machine. The first three rows come from the research run. The last two come from a second run on the same day, when the machine
was slower: plain code took about 1.2 times as long as before. Compare rows inside one run only.

| Run | Form | GCC 16.1 | Clang 21 | Faults found | Graph as data | Conditions and replaced defaults |
|---|---|---:|---:|---|---|---|
| 1 | Plain struct of components | 1.8 s | 1.4 s | At compile time | No | By hand |
| 1 | Constructor inference, one container template | 8.2 s | 15.8 s | At compile time | No | No |
| 1 | Descriptors, one container template | 14.3 s | 19.8 s | At compile time | Yes | Not tried |
| 2 | Plain struct of components | 2.0 s | 1.8 s | At compile time | No | By hand |
| 2 | **Registry with listed dependencies** | 7.4 s | 4.2 s | All in one run, at startup | Yes | Yes |

The registry erases each component's type when it is registered. The prototype reported a missing component, an ambiguity and a cycle
together, each naming its components, and the first two with file and line. It let a user component replace a default. A dependency list that did not match the
constructor failed to compile on both compilers, with our sentence in the error. It added about 1.4 KB per component to an optimised binary.

**MSVC, measured later the same day.** The same 200 components built with MSVC 14.44 in C++20 mode, best of three: 1.0 s for plain code
and 2.9 s for the registry, of which 1.5 s is the header alone. The program ran. The planted missing component, ambiguity and cycle were
all reported in one run, and a user component replaced a default. MSVC 14.52, the supported floor, is not installed yet.

**Limits of this measurement.** The registry was not optimised. With 1,000 components in one file, Clang took
9.5 s. GCC on Windows first hit an object-file limit, and took about 44 s once that limit was lifted. A real application spreads
components over module files, which compile in parallel. That spread was not measured.

**Conclusion.** The registry is the chosen form (D-05, closed). It costs build time that plain code does not, and it buys conditions, one
report with every fault, and a graph an agent can query. A generator that writes the registrations can follow later without a redesign.

## 4. Coroutine rules

| ID | Rule |
|---|---|
| TL-10 | We own a small task type, shaped like the C++26 task: lazy, bound to its scheduler, with a stop token. Third-party task types stay out of public headers |
| TL-11 | The task type carries no attribute of one compiler. The header checks the parameters of an awaiting function on every compiler (D-48) |
| TL-12 | A Clang build and the two clang-tidy coroutine checks run on every merge, whatever compiler ships the product |
| TL-13 | One event loop per core. A request stays on its loop. Blocking work goes to a separate bounded pool |
| TL-14 | A rollback is asynchronous, and a destructor cannot wait. Every path awaits the rollback, and a destructor only marks the connection as broken |
| TL-15 | A handler that fails often returns an error value. A throw cost 6 to 9 microseconds here, so a flood of invalid requests must not throw |

## 5. Packages and releases

| ID | Rule |
|---|---|
| TL-20 | Source distribution through our own vcpkg registry. Plain CMake `find_package` works without vcpkg |
| TL-21 | The release pins its dependencies as a registry baseline. vcpkg ignores a baseline set by a dependency, so each application names it. `jumper new` writes it, and `jumper doctor` checks it |
| TL-22 | API stability by semantic version. No binary promise. Static linking by default |
| TL-23 | `CMakePresets.json` holds one named command per task: `dev`, `asan`, `tsan`, `release` |
| TL-24 | Library hardening and the OpenSSF flags are on in every preset, for user builds too. Switching off is a named setting |
| TL-25 | Vendor headers stay out of public headers. This protects build time as well as P-08 |
| TL-26 | CT-01 to CT-08 in `research/04` bind the container image. CT-03, CT-04 and CT-08 at G2, the rest at G3 |
