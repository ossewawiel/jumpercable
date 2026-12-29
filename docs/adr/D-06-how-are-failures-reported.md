# D-06. How are failures reported?

Closed 2026-12-24.

- **The owner's words:** "go with both, exceptions as the default"
- **It means** an exception, unless the caller is expected to decide. A returned result is for outcomes such as "not found" or "already
  exists". The compiler warns when a returned result is ignored.
- **One translation at the edge.** The web layer turns both kinds into the same error reply, and both undo the transaction (TX-02).
- **What would reopen it:** agents keep picking the wrong kind in the usability trials. The fallback is exceptions for everything.
