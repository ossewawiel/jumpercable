# 05. Agents as users of the libraries

Status: interrogated 2026-12-24. Evidence and sources: `research/05`, sections 6 to 9.

## 1. The problem

No model has seen Jumpercable. An agent that opens a project will fill the gap with what it does know: Spring
annotations, and old C++ libraries that rank high in search results. Both compile in the agent's head and fail in ours.
The library must therefore teach itself, inside the package, in the first minutes of a task.

Being agent-ready does not set us apart. Spring Tools 5.5 already ships an agent plugin with 27 tools and stable
diagnostic codes, and userver ships agent rules. What none of them publishes is a measured result. This spec makes
the measurement a release gate.

## 2. API rules

| ID | Rule | Reason |
|---|---|---|
| AG-01 | Write 10 to 15 user sketches of 3 to 8 lines before a module's header exists. Derive the header from them | In the closest study, 64 percent of excess user code came from rigid or awkward interfaces |
| AG-02 | One obvious call per intent. A second way to do the same job needs a decision record. D-30 is one: plain calls by default, `co_await` only for many open connections or slow services | |
| AG-03 | No sketch contains a loop, branch or helper that the library could own | |
| AG-04 | Spring's term only where the behaviour matches (`01-spring-map.md`) | Agents search for names they expect |
| AG-05 | One include per module, plus one umbrella header | Missing includes were the most common C++ error class in one study, read at second hand |
| AG-06 | A wrong use fails in the user's line, with a sentence that says what to write instead | A compile error is feedback the agent cannot ignore |
| AG-07 | A name that agents guess repeatedly becomes the real name, or a deleted overload that points to the real one. A Spring name for a feature we changed always gets the deleted overload (D-28) | Fix the library, not the agent |
| AG-08 | Extension points may be deeper than user calls. They get their own sketches | Flat interfaces suit short tasks. A starter author needs more |
| AG-09 | Throw by default. Return a result only when the caller must decide, such as "not found" or "already exists" (D-06) | One rule replaces a judgement on every function |

## 3. What ships in the package

| ID | Item | Rule |
|---|---|---|
| AG-10 | Examples | One runnable program per task, found by task name. CI compiles and runs each one |
| AG-11 | Documentation | Markdown in the installed package, at the installed version. No network needed |
| AG-12 | `AGENTS.md` block | `jumper new` writes it and `jumper upgrade` maintains it. It holds the documentation path, the version, the commands, the differences from Spring and the libraries not to use. It stays under 8 KB |
| AG-13 | "Differs from Spring" page | Generated from the Change and Drop rows of the map |
| AG-14 | Error pages | One per code, installed locally (ERR-02) |
| AG-15 | Metadata | Components, routes, configuration keys and versions as JSON |
| AG-16 | Skills | At most four: create a service, port existing code, diagnose a fault, upgrade a version |
| AG-17 | Starter guidance | Each starter ships its own examples and agent notes. A third-party starter can too |

Examples lead. For interfaces a model had never seen, examples alone gave 67.2 percent first-try passes. Signatures alone
gave 43.0 percent, and prose about the mechanism gave 3.2 percent. That study used Python and small models, so it shows a
direction and not our number.

`llms.txt` is not planned. No controlled evidence shows that it helps.

## 4. Tools

| ID | Rule |
|---|---|
| AG-20 | The command line comes first. Any agent with a shell can use it. MCP, the protocol agents use to call tools, wraps the same commands |
| AG-21 | Commands for release 1: `new`, `check`, `graph`, `conditions`, `config`, `routes`, `explain`, `doctor`, `upgrade` |
| AG-22 | Success prints a few lines. A failure prints one line per fault, code first. Detail goes to a file whose path is printed |
| AG-23 | A check that knows its fix prints the fix as a patch |
| AG-24 | `jumper check` runs the built service in check mode and answers in under two seconds on the reference service. The registry form needs the build first; only a source scanner could skip it |

## 5. Porting existing C++

Closed in D-31: an agent can move existing C++ code into Jumpercable, in steps, until the port is complete and accurate. D-34
sets how it treats old bugs.

| Step | What the agent does | What proves it |
|---|---|---|
| 1. Guest | Starts Jumpercable inside the old program and hands over the existing connections | The old program behaves as before |
| 2. Record | Captures real requests, answers and database changes from the old code | The recording replays against the old code without a difference |
| 3. Move | Ports one operation at a time | The new code gives the recorded answers |
| 4. Retire | Removes the old path, then gives `main` to Jumpercable | Every operation is matched, or listed with a reason |

| ID | Rule |
|---|---|
| AG-40 | Record before the port starts. An agent that ports first and tests later grades its own work |
| AG-41 | Every operation has one state: matched, changed on purpose, or not proven. The report never hides the third |
| AG-42 | Old and new run side by side, so each step can be undone |
| AG-43 | The agent that ports an operation does not edit its recording |
| AG-44 | A bug in the old code is copied and put on the bug list. Its fix is a separate change, made after the operation is matched |
| AG-45 | A security hole is fixed during the port and marked as changed on purpose. The report names the hole and the old behaviour. **Limit:** if old code still reads the same stored data, the format cannot change alone. The hole goes to the owner at once, and the fix lands when the last old reader is gone or changes with it |

## 6. The release gate

A release is judged by fresh agents that build real tasks with the package as a user would install it. The method
follows the public evaluation that the Next.js team runs, adapted to C++.

**Tasks.** 40 at the start, 100 later. A public set is for tuning. A private set is for the gate.

| Tier | Example | Share |
|---|---|---|
| 1. One interface | Bind a settings struct with a constraint | 25% |
| 2. Feature | Add a resource with a table, a migration and tests | 30% |
| 3. Diagnose | Fix a misspelt key, a missing component, a cycle | 20% |
| 4. Upgrade | Move a service from the previous release | 10% |
| 5. Full service | HTTP, database, tokens, metrics and image | 15% |

**Arms.** Each release compares A, the shipped package, with C, the previous release. Each quarter adds B, headers with no
documentation, D, plain C++ libraries, and E, the same task in Spring Boot.

**Graders.** A trial passes only when all five pass:

1. It compiles with warnings as errors.
2. Hidden behaviour tests pass against the running service.
3. The sanitizers report nothing.
4. The structure checks pass, with no bypass of the framework.
5. No test or check file changed.

**Rules**

| ID | Rule |
|---|---|
| AG-30 | Report first-try pass rate with a 95 percent interval, resampled by task |
| AG-31 | Block the release if A is below C and the interval of the paired difference excludes zero |
| AG-32 | Block if a task fails that passed in every trial of the last two releases |
| AG-33 | Set no absolute target before two releases have supplied a baseline |
| AG-34 | Use at least one strong model, one mid-tier model and one agent from another vendor |
| AG-35 | Every failed trial becomes a better name, a better error, a new example or a repaired task |

**Cost.** The Next.js mean for Opus 5.6 was $2.84 per trial. At that rate 100 tasks with three trials cost about $850 per
arm. Our cost is unknown, because C++ builds may add turns.
