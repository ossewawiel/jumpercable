# D-34. When the old code has a bug, what does an accurate port do?

Closed 2026-12-24.

- **The owner's words:** "copy first, fix after, but fix security holes straight away"
- **It means** a port matches the old behaviour first, bugs included. Every bug found goes on a list. Each fix is a separate step after
  the operation matches.
- **The exception:** a security hole is fixed at once and marked as an agreed difference.
- **A limit:** a fix may change the format of stored data that other programs read. AG-45 covers this case: report at once, fix when the readers allow it.
- **It rules out** an agent that calls a mismatch a fix.
- **The kit, by default:** a guide, a recorder and a comparer. Agents do the rewriting, so no automatic converter is planned. The owner saw
  this default and did not object.
