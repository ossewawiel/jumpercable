# D-16. Which libraries sit behind our own interfaces?

Closed 2026-12-24.

- **Decision:** The first choices in `research/02`, section 4, confirmed by the thin slice. One to test early: Glaze, the JSON choice, needs C++23, and our public headers are C++20 (D-11). It must stay inside the library's own source files.
- **The owner's words,** for the group of defaults: "A Accept them all".
