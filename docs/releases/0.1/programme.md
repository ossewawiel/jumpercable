# Programme for 0.1: behaves like Spring

Status: approved by the owner on 2026-12-24, up to the decision in step 6. That decision fell on 2027-01-02 (D-84): go on. Step 7 starts
after the header changes of issue #26 and a second full measurement.
Work items and their status live in GitHub Issues, milestone `0.1`.

## 1. Goal and proof

timewarp, rebuilt on Jumpercable, gives the same answers as the Spring Boot original, on Windows and Linux. PetClinic REST, without its
login, is the second judge.

timewarp has four endpoints under `/api/v1`, plain SQL on PostgreSQL, one migration, health and metrics endpoints, a log level that changes
at run time, and JSON log lines. It uses no transactions, no login and no scheduled work.

## 2. Steps and gates

| Step | Work | Gate |
|---|---|---|
| 1. Set up | Repository, build files, one check, agent roles, safety rules, decision records | An empty library builds on GCC 14, GCC 15, Clang and Visual Studio 2026. The check refuses planted faults |
| 2. The judge | Tests that send the same requests to the original and to ours | They pass on Spring and catch planted faults. Their authors never write library code |
| 3. Five risky parts | Field lists, component list, conditions, request context, decorators, each tried alone | Each works on both systems, or the change it needs is written down |
| 4. Public headers | Example programs first, then headers. One designer, one critic | Fresh agents use them without help. The owner signs the risky ones. A fresh agent passes the rest |
| 5. Thin slice | One agent, one path through every tier | The path works. Memory and speed are measured against Axum and userver |
| 6. Decision | The owner reads the measurements and the real cost | Go on, redesign or stop. Then the 0.1 budget |
| 7. Build | Three agents at most, one module each | Definition of done in `docs/spec/06-agents-as-builders.md`, section 5 |
| 8. Proof | timewarp, then PetClinic REST | The same answers. Memory and speed on equal terms. STOP-1 and STOP-2 are read. The review is written |

## 3. Scope

**Modules, in build order:**

1. `jumper-base`, `jumper-config`, `jumper-container`, `jumper-app`, `jumper-log`
2. `jumper-async`, `jumper-net`, `jumper-json`, `jumper-http`, `jumper-web`
3. `jumper-sql`, `jumper-postgres`, `jumper-migrate`
4. `jumper-telemetry`, `jumper-ops`, `jumper-test`, and the `jumper` commands that the contracts below name

**Contracts in 0.1:**

| Group | IDs |
|---|---|
| Container | CTR-01, CTR-02, CTR-03, CTR-04, CTR-05, CTR-06, CTR-07, CTR-08, CTR-10, CTR-11 |
| Configuration | CFG-01, CFG-02, CFG-03, CFG-04, CFG-05, CFG-06, CFG-07, CFG-10 |
| Application | APP-01, APP-02, APP-03, APP-04, APP-05, APP-06, APP-07 |
| Request context | CTX-01, CTX-02, CTX-03, CTX-04, CTX-05, CTX-06 |
| Web | WEB-01, WEB-02, WEB-03, WEB-04, WEB-05, WEB-06, WEB-07, WEB-10, WEB-11, WEB-12, and the request-smuggling half of WEB-08 |
| Data | DATA-01, DATA-02, DATA-03, DATA-04, DATA-05, DATA-06, DATA-07 |
| Operations | OPS-01, OPS-02, OPS-03, OPS-04, OPS-05 |
| Tests, commands, errors | TST-01, TST-02, TST-03, TST-04, CLI-01, CLI-02, CLI-03, ERR-01, ERR-02, ERR-03 |

**Contracts left out:**

| IDs | Waits for |
|---|---|
| TX-01, TX-02, TX-03, TX-04, TX-05, TX-06, TX-07, TX-08 | 0.3 |
| SEC-01, SEC-02, SEC-03, SEC-04, SEC-05, SEC-06, SEC-07, SEC-08, SEC-09 | 0.3 |
| RES-01, RES-02, RES-03, RES-04, SCH-01, SCH-02 | 1.1 |
| CTR-09, CFG-08, CFG-09, WEB-09, and the HTTP/2 half of WEB-08 | No proof needs them yet. The 0.1 review gives each one a release |

**The thin slice goes wider than 0.1.** It also tries one transaction and one token check, because a design that cannot carry them must
fail early. That code is a probe and does not ship in 0.1.

**A forgotten middleware stops the start,** also in the two rare forms of D-61. The record names the few objects that cannot be asked. `container.hpp` and `app.hpp` changed for it after they were signed (issue #2).

**0.1 has no login,** so it is not fit for an open network. The release notes say so.

## 4. Roles

`.claude/agents/` holds the five roles. The architect uses Fable 5.2. The oracle author, the implementer and the reviewer use Opus 5.6. The
scout uses Haiku 5.5. The thin slice records tokens, retries and faults per role, and step 6 left the split as it is (D-84).

## 5. Gates that bind

The G1 rows of `docs/spec/04-quality-targets.md`, on Windows and Linux. The usability gate runs for the first time in step 4, on the headers
alone.

## 6. Budget

The budget comes in two parts (D-10, D-84). The first part is the header changes of issue #26 and the first five modules of section 3. It has
no amount, only this scope. Each module records its tokens, time and retries. After the fifth module work stops, and the owner sets the amount for the rest.

GitHub's standard test machines cost nothing in a public repository, and minutes are limited in a private one. The workflows
run on pull requests and on `main`: a newer push to a pull request cancels its older `check` run, and each merge to
`main` gets its own.

## 7. Risks

| Risk | The early sign |
|---|---|
| The interface passes every check and is still wrong | Fresh agents in step 4 ask how to do a common thing, or work around a header |
| timewarp shapes the design too much | The PetClinic sketches in step 4 need a new concept |
| JSON library needs C++23 in a public header | The Glaze trial in step 3 cannot stay inside `src/` |
| Windows falls behind Linux | A module's Windows run is red for more than one merge |
| The owner becomes the bottleneck | More than two headers wait for a signature (STOP-4) |

## 8. Documentation

Each module ships its example, an error page for each code, and its rows in the "differs from Spring" page.

## 9. Review

Written after step 8, in this folder, before the 0.2 programme starts.
