# D-11. How old a compiler and C++ version must it accept?

Closed 2026-12-24.

- **The owner's words:** "yes go with B", then "we can upgrade to vs 2026 for the latest"
- **It means** C++20 outside and C++23 inside. User code and public headers build as C++20. The library's own source files use C++23.
- **The Windows floor is Visual Studio 2026 (MSVC 14.52),** the first with finished C++23. Visual Studio 2022 is not supported.
- **Old code needs a new compiler, not a new language version.** Libraries built with Visual Studio 2015 or later still link, except those
  built with whole-program optimisation.
- **It rules out** `std::expected` and other C++23 library types in a public header. Jumpercable brings its own result type (see D-06).
- **What would reopen it:** a C++ house that wants Jumpercable and cannot leave Visual Studio 2022.
