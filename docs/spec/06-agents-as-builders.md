# 06. Agents as builders of the libraries

Status: interrogated 2026-12-24. Evidence and sources: `research/05`, sections 1 to 5 and 10. Claude Code changes monthly.
Recheck limits and names before the plan is written.

## 1. What the record teaches

| Lesson | Evidence |
|---|---|
| The judge decides the result, not the number of agents | Sixteen agents built a C compiler because GCC could judge the output. When the work became one large task, sixteen gave no gain over one |
| A passing suite can hide a wrong product | One port passed about 98 percent of its tests while about a quarter of production inputs matched |
| Few agents work better at the start | The Claude Code team advises three at a time at most, and never two on the same files |
| Verification lasts, rituals do not | Boris Cherny advised plan mode in January 2026. In December he said he had not used it for a long time. He kept the habit of giving Claude a way to check its work |

**Our main risk:** nothing external can judge a C++ interface. Agents can satisfy every check and still build the wrong
framework. Phases 1 to 3 and the human signature exist for that risk.

## 2. Phases

| Phase | Agents | Output | Exit gate |
|---|---|---|---|
| 0. Specification | One lead and researchers | This folder, with decisions closed | The owner approves |
| 1. Oracle | Two or three, who never implement | The Spring original running, acceptance tests for the contracts that the next release needs, a harness that sends the same input to both | Tests pass on Spring and fail on planted faults |
| 2. Contracts | One designer, one critic | Public headers, error codes and user sketches for tiers 0 to 2 | The sketches type-check. Fresh agents use them without help. The owner signs the risky headers, and a fresh agent reviews the rest (D-09) |
| 3. Thin slice | One | One path through every tier: settings, container, HTTP, one query, one transaction, token check, traces, health, image | The path is green, STOP-1 and STOP-2 are measured. **The code is discarded if the design was wrong** |
| 4. Core | Three at most, one module each | Tiers 0 to 2 | Full check, a fresh review, owner review for security and transactions |
| 5. Starters | A dynamic workflow over a queue | Tier 3, from one proven template | The same gate. The owner samples |
| 6. Hardening | Specialists for duplicates, performance, interface criticism and documentation | Less code, better errors | The usability gate and the G3 targets |

Only phase 5 suits a large number of agents. Phases 2 and 3 need one mind.

## 3. Roles, models and effort

Tune effort before changing model. If an agent skipped a file, raise effort. If it saw everything and was still wrong,
use a stronger model.

| Role | Writes | Never touches | Model and effort |
|---|---|---|---|
| Architect | Headers, decision records, module graph | Implementation | Fable 5.2, high |
| Oracle author | Acceptance tests, reference service | Implementation | Opus 5.6, high |
| Implementer | One module and its unit tests | Headers, acceptance tests, CI | Opus 5.6, medium. High for concurrency, security and transactions. Extra high for parsers |
| Starter author | One starter from the template | Core modules | Sonnet 5.6, medium. After two failures: Opus 5.6 |
| Reviewer | Findings on a diff, fresh context | Any file | Opus 5.6, medium. High for security |
| Scout | Answers from logs and searches | Any file | Haiku 5.5 |

These assignments are proposals. The thin slice records tokens, retries and defects per role, and the plan adjusts them.

## 4. Working rules

| ID | Rule |
|---|---|
| BD-01 | One worktree and one branch per agent. `git stash`, `git reset --hard` and force push are denied |
| BD-02 | The person or agent that writes an acceptance test never writes the code it judges |
| BD-03 | `docs/spec/`, acceptance tests, public headers, CI and lint rules are protected twice: denied to implementers locally, and owned by a human in CI. A cloud session with one repository loads the repository's hooks and deny rules. A project's cloud threads load neither, so CI is the gate that always holds |
| BD-04 | One script, `scripts/check.sh`, is the check. Its fast tier runs when an agent stops, on Linux and in the cloud. Its full tier runs in CI. `scripts/lane.sh` runs either tier in a container with one supported compiler |
| BD-05 | State lives in files. `features.json` holds one entry per contract, false at the start. CI sets it true. An agent cannot |
| BD-06 | A review has three rounds at most. Then the owner decides |
| BD-07 | Each design question has one owner and one decision record. Code links to the record |
| BD-08 | A repeated fault becomes a compile error or a lint rule first. A line in `AGENTS.md` is the last resort |
| BD-09 | A stub that needs a paragraph of excuse is a failed task |
| BD-10 | Every unattended run has a turn limit and a money limit |
| BD-11 | A gate counts only after it has been seen to fail on a planted fault |
| BD-12 | Unattended agents run in Claude's cloud, one repository per session. On the owner's machine they run in Linux containers, because Claude Code's command sandbox does not run on native Windows (D-29) |
| BD-13 | At each model release, remove one part of this setup, measure, and keep the removal if nothing got worse |
| BD-14 | Private code, names and data never enter this repository, in no form. What it tests with is public: timewarp and open-source applications (`research/07`) |
| BD-15 | Not used |
| BD-16 | Only the owner's main session merges: the one on the owner's machine that the owner talks to directly and that hands out the jobs. An agent that it starts is not the main session. It merges without asking the owner, its own changes included, when all checks are green and a fresh reviewer passed the change, measured against the specification, the decision records and the release programme. A change after the review goes back to the reviewer. To merge, it moves `main` forward to exactly the reviewed commit with a plain push, and never uses GitHub's merge button (the owner, 2026-12-29). When `main` has moved on, the branch first takes it in with a merge commit, and is then checked and reviewed again. Every other agent leaves its pull request open. **A pull request from outside is merged by the owner alone,** and no agent runs its code on the owner's machine. This covers the paths of BD-03 too. What the owner decides elsewhere stays with the owner, such as BD-06 and QA-05. The owner allowed this on 2026-12-27, again on 2026-12-28 after signing the first headers, once more after signing those of `jumper-async`, on 2026-12-29 after signing those of the web modules, and the same day after signing the check for a forgotten middleware (D-61), once more that day after signing those of `jumper-sql`, and on 2026-12-30 after signing those of `jumper-telemetry` and `jumper-ops`, and the same day after signing the check in `sql.hpp` for a struct that no row can fill. It holds until the next headers on the list of D-09 are ready to sign, and the owner signs those. After that, ask the owner again. A change to a header that is already signed goes to the owner first |
| BD-17 | Not used |

## 5. Definition of done for a module

1. Every contract it owns has a green acceptance test that has also been seen to fail.
2. The sketches compile, run and ship as examples.
3. The full check is green on every compiler in the support matrix, with sanitizers.
4. Its footprint and build cost are recorded.
5. Its error codes have pages, and its settings have metadata.
6. A fresh agent completed the module's usability tasks with only the installed package.
7. The public header is signed by the owner if it is on the risky list, or passed by a fresh reviewer if it is not (D-09).

## 6. The proof ladder

Closed in D-27. Each proof is a running service that Jumpercable must match. The original supplies the answers, so an agent
cannot grade its own work.

| Proof | The original | What it proves | What it does not |
|---|---|---|---|
| 1. timewarp | Spring Boot 4, Java 25, PostgreSQL, Flyway, four endpoints, 58 test files | We behave like Spring on REST, SQL and migrations. Footprint and speed on equal terms | No login and no existing C++ |
| 2. A private GraphQL service | A read-only service with recorded answers | We match recorded answers on a second database | Read-only, so nothing about writes. No login |
| 3. A private C++ service | One small service inside an older C++ program | A C++ house can adopt Jumpercable without leaving its code. First as a guest in the old program, then as a full port judged by recorded answers (D-31) | One service says little about a whole program |
| Later: a large private service | Many tables and operations | We carry a full production service | Too large for an early proof |

**A gap in the ladder:** proofs 1 and 2 have no login. Token security is first tested in proof 3, or by the reference service
in `04-quality-targets.md`. That reference service stays, because it allows a comparison with Axum, Go and userver.

**Design rule:** the limits of proof 3 bind from the start, so that it does not force a redesign.

## 7. What the planning phase receives and returns

**Receives:** this folder, with the design decisions closed in `07-open-decisions.md`.

**Returns:** a module graph with owners, the order of work, the repository layout, the protected file list, the hook and CI
design, the agent and skill files, a budget per phase, and spikes for the five mechanisms in `02-architecture.md`. The registry spike has a first version in `research/checks/registry`.

**Suggested model:** Fable 5.2 at high effort for the plan, then a fresh critic that has not seen the reasoning.

## 8. Records and work

Closed in D-25. The layout below is the lead's proposal inside that decision.

| Place | Holds | Who changes it |
|---|---|---|
| `AGENTS.md` | The short rules every agent loads, and where to look next | The lead. The owner approves |
| `docs/spec/` | What the product is and how it behaves | A closed decision changes it |
| `docs/adr/` | One short record per decision: the reason, the options, what would reopen it | The owner decides. The lead writes the record |
| `docs/releases/<version>/` | The programme of one release, and its review (`09-roadmap.md`, section 2) | The planner. The owner approves |
| `docs/research/` | Evidence with sources | Researchers |
| `docs/lessons.jsonl` | One line per repeated fault and the rule it became | Any agent, through a pull request |
| `docs/guide/` | Longer explanations for people. Agents do not load these | The documentation role |
| `features.json` | One entry per contract, true only when its test passed | The test run on GitHub. Never an agent |
| GitHub Issues | Every task, bug and question, with one milestone per release | Agents and people |

| ID | Rule |
|---|---|
| WK-01 | A task has one number, the GitHub issue number, and one status, on GitHub. No file repeats it |
| WK-02 | One issue, one branch, one pull request. The merge closes the issue |
| WK-03 | An issue holds the goal, the contracts by ID, the files in scope and the check that proves it. An agent can start from it alone |
| WK-04 | A fact lives in one file. Other files link to it |
| WK-05 | A decision made inside an issue moves to `docs/adr/` before the issue closes |
| WK-06 | A file that agents load stays short. A longer explanation goes to `docs/guide/` |
