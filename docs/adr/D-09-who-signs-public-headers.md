# D-09. Who signs public headers?

Closed 2026-12-24.

- **The owner's words:** "i approve the risky ones, fresh agent reviews the rest"
- **The owner signs:** the core (`jumper-base`, `jumper-config`, `jumper-container`, `jumper-app`, `jumper-async`), security (`jumper-security`, `jumper-jwt`), and data
  (`jumper-sql`, `jumper-tx`). A module that handles secrets or untrusted input in a new way joins this list: `jumper-telemetry` and
  `jumper-ops` joined it on 2026-12-30 (D-79).
- **A fresh agent reviews the rest.** It has not seen the reasoning of the agent that wrote the header.
- **Signed so far:** `jumper-base`, `jumper-config`, `jumper-container` and `jumper-app`, on 2026-12-28, as they stood in pull request #46 at commit
  `3c84f27`. `jumper-async`, `context.hpp` and `clock.hpp` of `jumper-base`, and the changed lines in `base.hpp`, `error.hpp`, `container.hpp` and
  `app.hpp`, on 2026-12-28, as they stood in pull request #50 at commit `e73c3d8`. `jumper-web`, `jumper-http`, `jumper-json`, and the changed lines
  in `describe.hpp` and `context.hpp`, on 2026-12-29, as they stood in pull request #53 at commit `0251355`. The change that finds a forgotten middleware, in
  `container.hpp`, `app.hpp`, `web.hpp` and `json.hpp`, on 2026-12-29, as it stood in pull request #9 of this repository at commit `d7bd6d0`.
  `sql.hpp` and `driver.hpp` of `jumper-sql`, and three corrected comments in `container.hpp` and `json.hpp`, on 2026-12-29, as they stood in pull request #12 at commit `b987515`.
  The changes in `describe.hpp`, `json.hpp`, `config.hpp`, `web.hpp`, `detail/route.hpp` and `sql.hpp` for a time and bytes, on 2026-12-30, as they stood in pull
  request #15 at commit `b6c3511`. `telemetry.hpp` with its `detail/parts.hpp`, `ops.hpp`, and seven sentences in `sql.hpp`, `config.hpp`, `container.hpp`,
  `app.hpp`, `web.hpp` and `log.hpp`, on 2026-12-30, as they stood in pull request #16 at commit `7ee9a37`.
  The check in `sql.hpp` for a struct that no row can fill, and one line each in `json.hpp` and `detail/route.hpp`, on 2026-12-30, as they stood in pull
  request #19 at commit `f5e241f`. The changes after the thin slice in `app.hpp`, `async.hpp`, `describe.hpp`, `config.hpp`, `container.hpp`, `http.hpp`, `json.hpp`,
  `postgres.hpp`, `driver.hpp`, `sql.hpp`, `telemetry.hpp` and `web.hpp`, on 2027-01-02, as they stood in pull request #28 at commit `3933883`. A later change to one of them goes back to the owner.
