# Checks behind the toolchain research

Small programs that produced the measured claims in `../03-cpp-toolchain.md` (marked [C]) and in `../../spec/08-toolchain.md`.
They are evidence, not framework code. Do not build on them. Object files and generated `*_50`, `*_200` and `*_1000` sources
are left out: `ct/g.py`, `ct/p.py` and `registry/gen.py` write them again.

| Folder | Shows |
|---|---|
| `wire` | One application header under generated metadata and under C++26 reflection |
| `infer` | Constructor inference |
| `ct` | Compile time of plain code, descriptors, inference and reflection |
| `registry` | A type-erased registry: all faults in one run, replaced defaults, compile time |
| `slib` | Static self-registration that vanishes from a static library |
| `tx` | Transaction wrapper: success, returned error, exception |
| `coro` | Two coroutine lifetime faults, and what detects them. `marks.cpp`: what Clang's marks on a task type refuse and warn about (D-48) |
| `mods` | Mixing modules and headers |
| `eh` | Cost of exceptions and `std::expected`; library hardening |
| `language-floor` | C++20 user code linked to a library built as preview C++23, on MSVC 14.44 |
| `desc` | A field list beside a plain struct. A forgotten or misspelt field fails to compile. MSVC 14.44 and Clang 21 in C++20 mode; GCC not tried |
