# D-84. What follows after the thin slice?

Closed 2027-01-02, in issue #6.

- **The owner's words:** "Go on with all 3". That was the answer to three questions with a recommendation each.
- **Go on, and repair the headers first.** The slice then gets the changes, and the full measurement runs again. The modules of step 7 start
  after that.
- **The header changes that the main session may prepare** are the groups A to D of issue #26: speed and memory, limits that are missing, a mark for empty fields,
  and doors for the library. The owner sees the exact text before signing it (D-09). The missing sentences, group E, come with the module that each belongs to.
- **The budget comes in two parts** (D-10). The first part is the round of header changes and the first five modules: `jumper-base`, `jumper-config`,
  `jumper-container`, `jumper-app` and `jumper-log`. This part has no amount. Its limit is the scope: work stops
  after the fifth module. Each module records its tokens, time and retries, and the owner sets the amount for the rest from those figures.

**What it rests on:** the full run of 2027-01-02 (`docs/releases/0.1/thin-slice.md`). By the medians the slice has 1.34 times
the memory peak of Axum, 1.39 times the share and 1.40 times the CPU for each request, and the limit of STOP-1 is 1.5. One run of ten refused
requests. userver has 3.85 times the peak of Axum, so the footprint half of STOP-2 does not hold.

**What it rules out:** a module of step 7 before the second full run, and work after the fifth module without an amount from the owner.

**What would reopen it:** a median of the second full run above the limit of STOP-1.

**Not decided here:**

- Whether agents build equally well on userver. Nobody measured that half of STOP-2.
- The split of the models over the roles. It stays as it is.
