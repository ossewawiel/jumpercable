# D-09. Who signs public headers?

Closed 2026-12-24.

- **The owner's words:** "i approve the risky ones, fresh agent reviews the rest"
- **The owner signs:** the core (`jumper-base`, `jumper-config`, `jumper-container`, `jumper-app`, `jumper-async`), security (`jumper-security`, `jumper-jwt`), and data
  (`jumper-sql`, `jumper-tx`). A module that handles secrets or untrusted input in a new way joins this list.
- **A fresh agent reviews the rest.** It has not seen the reasoning of the agent that wrote the header.
- **Signed so far:** `jumper-base`, `jumper-config`, `jumper-container` and `jumper-app`, on 2026-12-28, as they stood in pull request #46 at commit
  `3c84f27`. `jumper-async`, `context.hpp` and `clock.hpp` of `jumper-base`, and the changed lines in `base.hpp`, `error.hpp`, `container.hpp` and
  `app.hpp`, on 2026-12-28, as they stood in pull request #50 at commit `e73c3d8`. `jumper-web`, `jumper-http`, `jumper-json`, and the changed lines
  in `describe.hpp` and `context.hpp`, on 2026-12-29, as they stood in pull request #53 at commit `0251355`. The change that finds a forgotten middleware, in
  `container.hpp`, `app.hpp`, `web.hpp` and `json.hpp`, on 2026-12-29, as it stood in pull request #9 of this repository at commit `d7bd6d0`.
  `sql.hpp` and `driver.hpp` of `jumper-sql`, and three corrected comments in `container.hpp` and `json.hpp`, on 2026-12-29, as they stood in pull request #12 at commit `b987515`. A later change to one of them goes back to the owner.
