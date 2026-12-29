# D-22. Is a transaction a visible handle?

Closed 2026-12-24.

- **The owner's words:** "go with visible, pass the transaction along"
- **It means** a function that takes part in a transaction receives it as a parameter. A query that skips an open transaction fails with a
  code, unless the call says that it runs outside (TX-08).
- **It rules out** a transaction bound to a thread or carried invisibly in the context.
- **What would reopen it:** the first port changes too many functions that only pass the handle on.
