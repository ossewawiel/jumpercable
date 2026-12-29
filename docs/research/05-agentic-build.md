# 05. Agents as builders, agents as users

Research date: 2026-12-24. Scope: (A) how to build the framework with many coding agents. (B) how to make its libraries easy for coding agents to use.

**How to read the claims**

| Mark | Meaning |
|---|---|
| (no mark) | I opened the source and read the claim there. |
| **[S]** | Seen only in a search summary or a secondary page. Not opened. Verify before you rely on it. |
| **[I]** | My inference. No source states it. |
| not found | I searched and found nothing solid. |

Most Anthropic figures are self-reported. No outside party has reproduced them, unless the row says so.

---

## 0. Bottom line

1. **The test oracle decides the result, not the number of agents.** Every large success in the record had an external judge: GCC, a million-assertion test suite, the Lean checker, a hidden SQL suite. Where the oracle was weak, the output passed its checks and was still wrong (section 3).
2. **This project has no complete oracle.** Spring's documented behaviour covers part of it. Nothing external judges C++ API design, compile time or ergonomics. **[I]** This is the largest gap between us and the precedents.
3. **Start with few agents.** Published guidance says 3 to 5 teammates, or three parallel sessions. Scale only where many independent, failing, machine-checked tests exist.
4. **Split by module and context, not by job title.** The agent that owns a module owns its unit tests. A separate agent writes the acceptance tests and a fresh agent reviews the diff.
5. **For users, the library's value is less code to write.** In the closest study, agents reached about the same correctness with or without a library. 64% of the sampled excess code came from rigid or hard-to-use interfaces.
6. **Examples beat reference text for an unseen API.** Examples alone gave 67.2% pass@1. Signatures alone gave 43.0%. Descriptions of the mechanism gave 3.2%.
7. **Ship version-matched docs inside the package, with a short index in `AGENTS.md`.** `llms.txt` is cheap, but no controlled evidence shows that it helps.
8. **Gate releases on a private task suite with confidence intervals.** Next.js does this in public today. Section 9 adapts the method to C++.

---

# ANGLE A: building with many agents

## 1. What Claude Code offers now

Docs read 2026-12-24, under `code.claude.com/docs/en/`. The docs change often: recheck names and limits before you write the build plan.

### 1.1 Ways to run agents in parallel

The [overview](https://code.claude.com/docs/en/agents) lists five ways, and warns: "Running several sessions or subagents at once multiplies token usage."

| Surface | Purpose | Limits and exact settings | When Anthropic says not to use it |
|---|---|---|---|
| [Subagents](https://code.claude.com/docs/en/sub-agents) | Side task in its own context. Returns a summary. | `.claude/agents/*.md`. Frontmatter includes `tools`, `disallowedTools`, `model`, `effort`, `isolation: worktree`, `skills`, `mcpServers`, `permissionMode`, `omitClaudeMd`. Nesting depth up to 3 (`CLAUDE_CODE_MAX_SUBAGENT_SPAWN_DEPTH`). 64 concurrent, or 32 on machines with 4 GB or less, from v2.1.349 (`CLAUDE_CODE_MAX_CONCURRENT_SUBAGENTS`). Model and effort defaults: `CLAUDE_CODE_SUBAGENT_MODEL`, `CLAUDE_CODE_SUBAGENT_EFFORT`. | Frequent back-and-forth, phases that share context, a quick targeted change, or when latency matters. |
| Agent view (`claude agents`) | One screen for background sessions. | Research preview. | |
| [Agent teams](https://code.claude.com/docs/en/agent-teams) | Peers with a shared task list and a mailbox. | Experimental and off by default: `CLAUDE_CODE_EXPERIMENTAL_AGENT_TEAMS=1`. 3 to 5 teammates, 5 to 6 tasks each. Interactive only, not `claude -p`. No worktree isolation: partition files by hand. Split panes need tmux or iTerm2, so WSL on Windows. Hooks: `TeammateIdle`, `TaskCreated`, `TaskCompleted` (exit 2 blocks). | Sequential tasks, edits to the same file, many dependencies. "Three focused teammates often outperform five scattered ones." |
| [Dynamic workflows](https://code.claude.com/docs/en/workflows) | A JavaScript script holds the plan and starts dozens to hundreds of agents. | `agent()`, `pipeline()`, `parallel()`, `phase()`, `schema`. Stored in `.claude/workflows/`. Keyword `ultracode`. 16 concurrent by default (`CLAUDE_CODE_WORKFLOW_MAX_CONCURRENT_AGENTS`, 1 to 256). 1,000 `agent()` calls per run. `workflowSizeGuideline`: small, medium (default), large. Warning above 25 agents or 1.5M projected tokens. Resumes only in the same session. No user input mid-run. The script itself has no file or shell access. | "Most traditional coding tasks do not need a panel of 5 reviewers" ([team post, 2026-06-02](https://claude.dev/blog/a-harness-for-every-task-dynamic-workflows-in-claude-code/)). |
| [Projects](https://code.claude.com/docs/en/claude-projects) | A coordinator starts cloud threads. The docs list "Build what `docs/spec.md` describes" as a use. | Public beta. Cloud threads default to Opus. **They do not load the repository's deny rules or hooks**, so CI must hold every rule. No setting for the number of threads. | |

### 1.2 Supporting features

| Feature | What matters for a long build |
|---|---|
| [Worktrees](https://code.claude.com/docs/en/worktrees) | `claude --worktree <name>` creates `.claude/worktrees/<name>` on branch `worktree-<name>`. The base is the default branch unless `worktree.baseRef: "head"`. `.worktreeinclude` copies ignored files. [`worktree.sparsePaths`](https://code.claude.com/docs/en/large-codebases) checks out only named directories. |
| `/batch` | Plans one large change, then starts 5 to 30 worktree-isolated subagents. Each opens a PR. |
| [`/goal`](https://code.claude.com/docs/en/goal) | A fresh model checks a condition after each turn. It reads only the conversation: it does not run commands or open files. The condition must be provable from printed output. Up to 4,000 characters. Works with `-p`. |
| [Hooks](https://code.claude.com/docs/en/hooks) | A `Stop` hook with **exit 2** blocks the end of a turn. Exit 1 does not: Claude finishes anyway. The block is overridden after 8 in a row with no tool call (`CLAUDE_CODE_STOP_HOOK_BLOCK_CAP`). The default timeout is 10 minutes, which is short for a C++ build. |
| [Skills](https://code.claude.com/docs/en/skills) | Loaded on demand. `description` plus `when_to_use` is cut at 1,536 characters in the listing. After compaction, only the first 5,000 tokens of a skill are re-attached. |
| [Memory](https://code.claude.com/docs/en/memory) | `CLAUDE.md` per directory loads on demand. `AGENTS.md` is read natively from v2.1.277, but only when no `CLAUDE.md` exists there or above. Otherwise import it from `CLAUDE.md`. |
| [Code review](https://code.claude.com/docs/en/code-review) | `/code-review low..max` runs locally and reads `REVIEW.md`. `/code-review ultra` runs a cloud fleet that reproduces each finding: research preview, about $5 to $25 per run. The managed GitHub service needs Team or Enterprise. |
| [Auto mode](https://code.claude.com/docs/en/permission-modes) | Default in the terminal and VS Code since August 2026. A classifier checks actions and asks after 3 blocks in a row or 20 in total. In [Anthropic's test](https://claude.com/resources/articles/auto-mode-default-in-claude-code) with 1,053 people, humans caught about 14% of planted dangerous commands. Auto mode blocked 89%. |
| [Sandbox](https://code.claude.com/docs/en/sandboxing) | The Bash sandbox **does not run on native Windows**. It needs Linux, macOS or WSL2. |
| [Scheduling](https://code.claude.com/docs/en/scheduled-tasks) | `/loop` inside a session. `/schedule` for cloud scheduled tasks (formerly routines): research preview, triggered by time, API or GitHub event. |
| Cloud sessions | `claude --cloud "..."`. Ubuntu image, limited network by default, `/remote-env` for setup. |
| [Code intelligence](https://code.claude.com/docs/en/plugins/code-intelligence) | The `clangd-lsp` plugin gives C++ definitions, references and diagnostics. The team has published no measurement of its benefit that I found. |
| [Best practices](https://code.claude.com/docs/en/best-practices) | On parallel agents: "You get parallelism or a fresh pair of eyes out of it, but not a smarter answer." Before an unattended run, answer five questions: what is done, can it check itself, what may it touch, what stops it (`--max-turns`, `--max-budget-usd`), who signs off. |
| Advisor tool | Deprecated. Off from 2027-01-05. Do not design around it. |

**[I]** Three facts shape our setup. The machine runs Windows 11, so unattended agents belong in WSL2 or containers. Cloud threads skip local hooks, so CI is the only gate that always applies. Agent teams are experimental and lack isolation, so they suit design debate better than code production.

---

## 2. How the Claude Code team works

### 2.1 First-hand: Boris Cherny

| Date | Source | What he says |
|---|---|---|
| 2026-01-02 | [X thread](https://x.com/bcherny/status/2007179832300581177), read through a [mirror](https://threadreaderapp.com/thread/2007179832300581177.html) | His setup is "surprisingly vanilla". Five sessions in the terminal, 5 to 10 more on the web. One `CLAUDE.md` shared in git; the team adds to it several times a week when Claude errs. Most sessions start in plan mode. Slash commands for every repeated inner loop. A `PostToolUse` hook formats code. A pre-approved allowlist, not `--dangerously-skip-permissions`. The top tip is a way for Claude to verify its work: "it will 2-3x the quality of the final result". That number is his estimate, not a measurement. |
| 2026-01-31 | [X thread](https://x.com/bcherny/status/2017742741636321619) (team tips) | 3 to 5 worktrees at once is the "single biggest productivity unlock". A second Claude reviews the plan as a staff engineer. When work goes sideways, stop and re-plan. After each correction, have Claude update `CLAUDE.md`, then edit it ruthlessly. Anything done more than once a day becomes a skill. |
| 2026-07-17 | Thread on steps of AI adoption (same mirror) | At each step, first give Claude an end-to-end check, auto mode, and automated code and security review. Only then move to `/loop`, `/batch`, workflows and worktree isolation. |
| 2026-12-20 | [Podcast transcript, Lex Fridman #507](https://lexfridman.com/boris-cherny-katelyn-lesse-transcript) | Claude has written 100% of Claude Code "for about a year". About 90% of his own code now goes through Projects, where Claude fans out the work. **"A year ago, I used plan mode for all my work ... I haven't used plan mode in a really, really long time."** He stopped reading the code about six months ago, and adds that some parts of the system still need it. |
| 2026-12-20 | Same transcript, on more agents | He calls it a "misconception that if you have a problem, you should just throw more agents at it". "Unless a problem is hard enough, it just needs, like, one agent." Migrations are the case that parallelizes. |

**His January advice is out of date in one respect.** Most retellings still say "start in plan mode". He no longer does. The habits that persisted are verification, shared written lessons and isolation.

The share of agent-written code varies by source. He says 100% for Claude Code. An [Anthropic engineering article of 2026-09-14](https://claude.com/resources/articles/agentic-coding-is-straining-ci-heres-how-we-scaled-test-impact-analysis-at-anthropic) says 80% for the whole company. [Scaling agents](https://www.anthropic.com/institute/scaling-agents) (2026-12-15) says more than 90% of merged changes.

### 2.2 First-hand: other team members

| Date | Source | Practice and figures |
|---|---|---|
| 2026-07-21 | [Cat Wu and Thariq Shihipar, transcript](https://simonwillison.net/2026/Jul/21/cat-and-thariq/) | Critical core code still has an owner who reviews by hand. Outer layers are reviewed by Claude alone. That trust took more than six months to build. PRs that caused incidents go into an eval set. |
| 2026-10-15 | [Solving code review](https://claude.dev/blog/solving-code-review-at-anthropic/) | Risk tiers need 0, 1 or 2 humans. An agent's approval never counts as a human's. One PR ran more than 50 review rounds overnight. After a cap of 3 rounds and diff-only re-review, changes that needed 5 or more rounds fell from 8.9% to 1.5%. |
| 2026-11-16 | [Verification](https://claude.dev/blog/how-the-claude-code-team-thinks-about-verification/) | End-to-end tests first, then property tests, then differential tests ("the old system is the oracle"). After 3 failed rounds, stop and bring a human. One tuned reviewer beats stacked reviewers. "If a change can modify the check that judges it, the check is broken." |
| 2026-12-08 | [PRs doubled every 45 days](https://claude.dev/blog/our-prs-doubled-every-45-days/) | 3,099 PRs a week (June 1) to 38,876 (November 9). Reverts per 1,000 fell from 4.9 to 1.6. About a third merge with no human. |
| 2026-12-16 | [Rethinking best practices](https://claude.dev/blog/rethinking-claude-code-best-practices/) | Write acceptance tests first, have a human review them, then deny edits: `Edit(/tests/acceptance/**)`. One `scripts/check.sh` serves both the Stop hook and CI. `CODEOWNERS` covers every file that decides what passes. **"Run three at a time at most, and not two that touch the same files."** |
| 2026-07-24 | [New rules of context engineering](https://claude.dev/blog/the-new-rules-of-context-engineering-for-claude-5-generation-models/) | More than 80% of the system prompt was removed with no measurable loss. Specs should point to rich references: test suites, code in another codebase, rubrics. Keep `CLAUDE.md` light and mostly gotchas. |
| 2026-06-03 | [How we use skills](https://claude.dev/blog/lessons-from-building-claude-code-how-we-use-skills/) | Verification skills had the "most measurable impact". The Gotchas section carries the most signal. |

### 2.3 Retellings (lower weight)

- [Fortune, 2026-06-11](https://fortune.com/2026/06/11/anthropic-claude-boris-cherny-doesnt-write-code-by-hand-anymore/) quotes Cherny: he manages a few hundred agents, some days thousands. The bottleneck moved from writing, to review, to maintainability and security.
- [WorkOS recap, 2026-06-02](https://workos.com/blog/boris-cherny-claude-code-acquired-interview-takeaways) says he writes loops rather than prompts.
- Fortune reports his figure of six days for the Bun port. Bun's own post says 11 days. Prefer Bun's post.

---

## 3. Large builds: what happened

### 3.1 The precedents side by side

| Build | Scale and cost | Oracle | Result | What broke |
|---|---|---|---|---|
| [C compiler](https://www.anthropic.com/research/building-c-compiler) (2026-02-05, Opus 4.6) | 16 agents, about 2,000 sessions, two weeks, 2B input and 140M output tokens, just under $20,000 | GCC torture and other suites; GCC as live reference | 100,000 lines of Rust. Builds Linux 6.9 on x86, ARM and RISC-V. 99% on most suites. | New features often broke old ones near the end. Generated code is slower than GCC with optimization off. Rust quality is "nowhere near" an expert's. |
| [Bun, Zig to Rust](https://bun.com/blog/bun-in-rust) (2026-07-08, pre-release Fable 5) | About 50 workflows over 11 days, 64 agents at peak, about $165,000 | Existing TypeScript suite, over 1M assertions, independent of the implementation language | 535,496 lines of Zig replaced. 100% of tests pass, none skipped. | 19 regressions found after merge, all fixed. |
| [Messages API to Rust](https://www.anthropic.com/research/migrating-api-to-rust) (2026-11-25) | First version in about a week | About 700 integration tests, then the live system | About 70% less CPU per request. About 20% lower median time to first token. | **Rust passed about 98% of tests while only about a quarter of production inputs matched.** An audit found more than 100 weakened assertions in ported tests. |
| [SQLite from its manual](https://cursor.com/blog/agent-swarm-model-economics) (Cursor, 2026-07-20) | Four hours to the first cut-off. $1,339 to $10,565 per model mix. | Hidden `sqllogictest`. Agents did not know it existed. | New harness: 73% to 85% at four hours, 100% later. | With one model, the old harness logged more than 70,000 merge conflicts in two hours. It built three separate SQL packages. |
| [Web browser](https://cursor.com/blog/scaling-agents) (Cursor, 2026-01-14) | Hundreds of agents, close to a week, over 1M lines | None that was complete | A proof of concept. | It "fell far short of polished software" ([Cursor, 2026-07-20](https://cursor.com/blog/agent-swarm-model-economics)). |
| [Fermat proof, repeat run](https://claude.dev/blog/safely-scaling-multi-agent-teams-with-fable-5-2/) (2026-11-09, Fable 5.2) | 1,000 agents, 28.7 hours | Lean proof checker: a complete oracle | Proof reproduced with no human steering. | One shared machine hit its limit at about 100 agents. More than half of those runs were stopped or restarted. |
| [Mathematics library](https://www.anthropic.com/research/tools-for-a-golden-library) (2026-12-23) | 24,957 definitions, about 77M lines of Lean | Lean checks proofs. Nothing automatic checks that a definition is the right one. | The author built a separate role system to judge definitions. | A model that read a large library praised its care. Sampled external libraries had about 1% critical or major errors. |

**[I]** The last row is the closest match to our hard part. A public header is like a definition. It can compile, pass tests and still be the wrong notion.

### 3.2 The C compiler case in depth

Source for this section: [Carlini, 2026-02-05](https://www.anthropic.com/research/building-c-compiler).

**The harness**

- Each agent runs `claude -p` in an endless shell loop, in its own Docker container.
- A bare git repository is the only shared state.
- To claim work, an agent writes a file such as `current_tasks/parse_if_statement.txt` and pushes it. If two agents choose the same name, git rejects the second.
- No orchestrator exists. Agents do not message each other. Each takes the "next most obvious" problem.
- When an agent is stuck, it keeps a document of failed approaches and remaining tasks.

**The rules he derived**

| Rule | Reason |
|---|---|
| Make the verifier nearly perfect. | Otherwise "Claude will solve the wrong problem". |
| Add CI that blocks a commit which breaks existing behaviour. | Late in the project, new work often broke old work. |
| Write test output for the model. Print a few lines, log the rest to a file, put `ERROR` and the reason on one line. | Long output fills the context. One-line errors can be found with grep. |
| Precompute summary figures. | The model should not have to recompute them. |
| Offer a `--fast` run of 1% or 10%. Keep the sample fixed per agent and random across agents. | The model cannot tell time and will run tests for hours. The fleet still covers every file. |
| Keep READMEs and progress files current. | Each session starts with no memory. |

**Where parallel work stopped.** With hundreds of independent failing tests, each agent took a different one. At a 99% pass rate, each agent took a different open-source project to compile. Then the agents reached the Linux kernel, which is one large task. All 16 met the same bug, fixed it, and overwrote each other. Sixteen agents gave no gain over one.

**The fix was an oracle, not more coordination.** GCC compiled a random majority of the kernel files. The new compiler built the rest. If the kernel failed, the fault lay in that subset. Each agent then had a different bug to fix.

**Specialists came later.** One agent merged duplicate code. One worked on compiler speed. One worked on output efficiency. One criticized the design from a Rust expert's view. One kept the documents.

**What it does not prove for us [I]**

| Compiler | Framework |
|---|---|
| The interface was fixed: the C language. | The interface is the product, and we must design it. |
| Decades of public tests existed. | We must write most tests ourselves. |
| A known-good program could be swapped in, file by file. | Spring can be a reference at the HTTP, configuration and lifecycle level. It cannot be linked into C++. |
| Weak internal code quality was acceptable. | Users read the headers and build on them. |
| No one had to maintain it. | Binary and source compatibility matter after release 1.0. |

### 3.3 Rules that recur, with evidence

| Rule | Evidence |
|---|---|
| **Keep state in files.** One feature list, one progress log, one start script. | [Effective harnesses](https://www.anthropic.com/research/effective-harnesses-for-long-running-agents) (2025-11-26): more than 200 features in JSON, all `"passes": false`. Agents may change only `passes`. JSON was overwritten less often than Markdown. |
| **Separate the evaluator from the generator.** | [Harness design](https://www.anthropic.com/research/harness-design-long-running-apps) (2026-03-24): agents praise their own work. A solo run cost $9 and its core feature failed. The harness run cost $200 and worked. "Out of the box, Claude is a poor QA agent": the evaluator needed tuning. |
| **Separate the test author from the implementer. Lock the statements.** | [Mathematics library](https://www.anthropic.com/research/tools-for-a-golden-library): the test writer never sees the code. Definitions lock when proof work starts. Editing them later is like "handing the students an eraser". |
| **Test the judge.** | [Migration article](https://claude.com/resources/articles/ai-code-migration) (2026-07-16): run the judge on good code and on code broken on purpose. |
| **Fix the process, not the output.** | [Bun](https://bun.com/blog/bun-in-rust): a repeated error becomes a new rule in the porting guide, and the work is generated again. |
| **Trial run before fan-out.** | Bun ran 3 files before 1,448. |
| **Let reviewers see only the diff.** | Bun: one implementer, two adversarial reviewers, one fixer. |
| **Forbid shared-state commands.** | Bun: agents ran `git stash` and `git reset --hard` over each other. Git was then banned, except to commit named files. |
| **Refuse justified stubs.** | Bun's reviewer rule: if a workaround needs a paragraph to justify it, "the code is wrong". |
| **Record shared decisions once. Give each question one owner.** | [Cursor, 2026-07-20](https://cursor.com/blog/agent-swarm-model-economics): two planners built the same concept twice. The fix was that no two subtrees decide the same question, and code links back to its design document. Engine code fell from 64,305 to 9,908 lines in one model mix. |
| **Watch for megafiles.** | Same post: the hottest file in the old run had 7,771 conflicts from 1,173 agents. |
| **Avoid flat locking at scale.** | [Cursor, 2026-01-14](https://cursor.com/blog/scaling-agents): 20 agents slowed to the throughput of two or three. Agents avoided hard tasks. Planner and worker roles fixed most of it. |
| **Do not add a central integrator by default.** | Same post: the integrator became the bottleneck. |
| **Budget disk and I/O for compiled languages.** | [Cursor, 2026-02-05](https://cursor.com/blog/self-driving-codebases): once memory was capped, the disk became the hotspot, because hundreds of agents compiled at once. Bun also ran out of disk and I/O. |
| **Remove scaffolding as models improve.** | Harness design: every component "encodes an assumption about what the model can't do". |

**Two sources disagree on locks.** Carlini's file lock worked with 16 agents. Cursor's shared status file failed with 20. The difference I see is granularity: one file per task under git, against one shared file under a lock. **[I]**

**Two sources disagree on broken commits.** Carlini and Anthropic gate every commit. Cursor says that a demand for 100% correctness on every commit "caused major serialization", and it prefers a separate green branch. For a library with a public API, I would keep the gate. **[I]**

### 3.4 Newer findings that contradict common advice

[Unhobbling agent harnesses](https://claude.dev/blog/unhobbling-agent-harnesses/) (2026-12-08) measured common additions on a toy customer-support benchmark, not on coding:

| Addition | Extra cost | Quality gain |
|---|---|---|
| Fixed verification ritual | +23% | none |
| Reviewer on every tool call | +89% | none |
| Mandatory delegation | +55% | none reported |
| "Be extra careful" in the prompt | +11% | none reported |
| Token budget set too small | | Late tickets fell from 100% to 41% |

The post adds that one agent with skills "often outperformed a pre-defined team of specialist sub-agents".

---

## 4. Model and effort routing

Sources: [model configuration](https://code.claude.com/docs/en/model-config), [choosing a model](https://platform.claude.com/docs/en/about-claude/models/choosing-a-model), and the model table in the bundled `claude-api` skill (cached 2026-12-10). Prices are dollars per million tokens.

| Model | Input / output | Cache read | Default effort in Claude Code | Documented use |
|---|---|---|---|---|
| Fable 5.2 (`claude-fable-5-2`) | 8 / 40 | 0.20 | medium (API: high) | Architecture planning, major refactors, leading many subagents, work of hours or days |
| Opus 5.6 (`claude-opus-5-6`) | 4 / 20 | 0.20 | medium | Most coding, complex systems work. "Most workloads start with Claude Opus 5.6." |
| Sonnet 5.6 (`claude-sonnet-5-6`) | 2 / 10 | 0.10 | medium | Well-scoped work from a spec, bug fixes, repeated review |
| Haiku 5.5 (`claude-haiku-5-5`) | 0.10 / 0.50 up to a 100K prompt, then 0.50 / 2.50 | 0.01, then 0.05 | medium | Search, logs, classification |

All four have a 1M context. Effort levels are `low`, `medium`, `high`, `xhigh`, `max`. Fable 5.2 and Opus 5.6 require 30-day data retention.

### 4.1 What the measurements say

From [cost and intelligence](https://platform.claude.com/docs/en/about-claude/models/optimizing-for-cost-and-intelligence), unless noted:

- **Tune effort before you change the model.** "Tuning effort often works better than switching models."
- **Run cheap, then retry failures.** If a check exists, run at `low` and re-run the failures at `high`. That cost about 40% less at the same pass rate.
- **Delegation to cheaper models paid off in two cases only**: routine work with a long cost tail, and work larger than one context window. For a dependent chain, one strong model at lower effort won "in every case measured on earlier models".
- Opus 5.5 with Sonnet 5.5 subagents cost about a third less than Opus alone, at the same score. Haiku 5.5 subagents cut cost by 32% and lost 4 points.
- Fable 5.2 as orchestrator added 19% cost at the same score, in that test.
- Prompt caching is usually the largest cost lever.

**Which lever to use** ([Hallie, 2026-07-07](https://claude.com/resources/articles/claude-model-and-effort-level-in-claude-code)): if Claude skipped a file or a test, raise effort. If it had the context, tried, and was still wrong, use a stronger model.

**Hidden edge cases repay effort** ([Shihipar, "Spending your effort"](https://claude.dev/blog/spending-your-effort/)): on an HTML sanitizer task, Fable 5.1 passed 1 of 5 at `low` and 5 of 5 at `xhigh`. His feature loop is: interview for the spec, build at `low`, verify at `high`.

**An independent data point.** In [Cursor's SQLite runs](https://cursor.com/blog/agent-swarm-model-economics), a strong planner with cheap workers cost $1,339. One frontier model for both roles cost $10,565. Quality was similar. Cursor sells the worker model, so treat the ranking with care.

### 4.2 Routing for this project [I]

| Work | Model and effort | Escalate when |
|---|---|---|
| Architecture, module graph, public headers | Fable 5.2 `high`, then human approval | |
| Core container, async runtime, HTTP, security | Opus 5.6 `medium` or `high` | Two failed attempts: one effort level up, then Fable 5.2 |
| Parsers, crypto glue, concurrency tests | Opus 5.6 `xhigh` | Sanitizer or fuzz failures persist |
| Starter modules from a finished template | Sonnet 5.6 `medium` | The acceptance test fails twice |
| Acceptance tests from Spring's documents | Opus 5.6 `high`, never the implementer | |
| Review of a diff | Opus 5.6 `medium`, fresh context | Security-sensitive diff: `high` plus a human |
| Log triage, search, mechanical renames | Haiku 5.5 | |

---

## 5. The case against many agents

| Finding | Figure | Source |
|---|---|---|
| Token cost | Multi-agent systems use 3 to 10 times the tokens of a single agent. | [When to use multi-agent, 2026-01-23](https://claude.com/resources/articles/building-multi-agent-systems-when-and-how-to-use-them) |
| Token cost in teams | About 7 times a standard session when teammates run in plan mode. | [Costs](https://code.claude.com/docs/en/costs) |
| Coding parallelizes less than research | Research gained 90.2%, at about 15 times the tokens of chat. "Most coding tasks involve fewer truly parallelizable tasks than research." | [Research system, 2025-06-13](https://www.anthropic.com/research/multi-agent-research-system) |
| Role splits waste effort | Planner, implementer, tester and reviewer agents spent more on coordination than on work. | [Same article, 2026-01-23](https://claude.com/resources/articles/building-multi-agent-systems-when-and-how-to-use-them) |
| Sublinear speed-up | Team scaling factor 0.38 to 0.91 over 14 internal tests. 100 agents reached 95% of the score about 10 times faster than 10 agents, for 1.14 times the tokens. At the 50% mark they used 2.5 times the tokens. | [Scaling agents, 2026-12-15](https://www.anthropic.com/institute/scaling-agents) |
| A better model beats a bigger team | One Opus 5.5: 1.9 times the baseline. Four Opus 5: 1.4 times. | Same |
| Less durable code | After a month, 75% of agent code was still in place, against 85% of human code. | Same |
| Duplicate work | 18 of 30 agents created the same branch, `mvp-game-loop`. | [Multi-agent systems, 2026-08-13](https://www.anthropic.com/research/multiagent-systems) |
| Open-ended creation is weak | Swarms that built a game for 12 hours all produced poor games. A "CEO" role changed little. | Same |
| Spread of errors | Agents spread a false claim that delayed a needed migration. Rules piled up. Shared GitHub limits ran out. Clear rules and quotas worked. Incentives mostly did not. | [Governance, 2026-12-09](https://www.anthropic.com/research/multi-agent-governance) |
| Review does not converge alone | More than 50 rounds on one PR before a cap. | [Code review, 2026-10-15](https://claude.dev/blog/solving-code-review-at-anthropic/) |
| Equal budgets | A single agent matches or beats many at equal thinking tokens. The task was multi-hop reasoning, not coding. **[S]** | [arXiv 2604.02460](https://arxiv.org/abs/2604.02460) |

**When one agent wins:** the work is a dependent chain, fits one context, touches the same files, or needs one design mind.

**When many agents win:** many independent tasks exist, each has its own check, and speed is worth more than tokens.

Not found: a software-engineering study that compares one agent with many at the same token budget.

---

# ANGLE B: libraries that agents use well

## 6. What makes an API easy for an agent

### 6.1 The closest study: agents that design libraries for agents

[LibraryDesignBench](https://arxiv.org/abs/2609.36730) (2026-09-29; [code](https://github.com/SprocketLab/librarydesignbench)). Agents design a library. Weaker agents then use it on hidden tasks. The score is the squared test-pass fraction times the simplicity of the user's code. It covers 15 tasks and 242 problems in four languages: Python, Rust, TypeScript and Haskell. C++ is not among them.

| Finding | Figure |
|---|---|
| Library quality shows as less code, not as correctness. | Test pass 84.1% to 86.6% across libraries. No library: 86.4%. |
| Score of an expert production library, no library, best agent design | 46.6, 34.4, 48.9 (Opus 5.5) |
| Main cause of excess user code | 64% rigid or hard-to-use interfaces. 14% missing features. |
| Users rebuild what exists. | 41% of 13,562 rebuilt lines repeat a function that the library shipped but hid or broke. |
| Some users never look. | 24% of trials did not open the library, under a minimal prompt. |
| Agents search for names they expect. | Seen but unused symbols: 17% to 22%. |
| Designers copy known designs. | 11 of 15 tasks reproduced the production library's abstractions. |
| Agent-first guidance helps a little. | 44.1 to 46.4. Design cost rose from $4.51 to $8.24. Correctness fell slightly. |

**The method that raised the score** (the paper's Appendix I):

1. Write 10 to 15 user programs first, 3 to 8 lines each, before the API exists.
2. No sketch may hold a loop, branch or helper that the library could own.
3. Derive the public API from the sketches.
4. Give fresh agents only the task, the installed library and its README.
5. Where they guess a name wrong or write more than the sketch, fix the library, not the agent.
6. Freeze each sketch as a runnable example.
7. In the README, put the examples first and the reference after them.

The prompt also prefers one verb per intent, defaults for the common case, and "big flat surfaces over layers".

**Caution [I].** That last preference conflicts with a framework that people extend. The study scores short tasks, not years of maintenance. Use the method for starters and entry points. Do not apply it to extension interfaces without a test.

### 6.2 Evidence by technique

| Technique | Evidence | Strength |
|---|---|---|
| **Runnable examples** | [NovelAPIBench](https://arxiv.org/abs/2606.03657) (v2 2026-09-28), unseen Python APIs, open models of 7B to 32B. Pass@1: examples 67.2%, source 50.0%, signatures 43.0%, mechanism text 3.2%, examples plus signature 69.5%, everything 71.4%. | Strong for small models |
| **Always-present docs index** | [Vercel, 2026-01-27](https://vercel.com/blog/agents-md-outperforms-skills-in-our-agent-evals), new Next.js 16 APIs: no docs 53%, skill 53%, skill with explicit instruction 79%, 8 KB index in `AGENTS.md` 100%. In 56% of cases the skill was never invoked. | Good. Vendor test, one framework |
| Same, on newer models | [Next.js evals](https://nextjs.org/evals/agents-md) (last run 2026-12-12): the strongest models score 100% with and without docs. Sonnet 5 rises from 82% to 100%, Sonnet 4.6 from 43% to 75%. | Good. The gain shrinks as models improve |
| **Repository overviews in `AGENTS.md`** | [ETH Zurich](https://arxiv.org/abs/2602.11988) (v3 2026-09-29): no significant change in success, and at least 20% more cost for generated files. Human-written files gave +2.4%, not significant. Where no other docs existed, generated files helped by 2.7%. | Good. Python only |
| Efficiency of `AGENTS.md` | [Lulla et al.](https://arxiv.org/abs/2601.20404) (v2 2026-03-30), 124 PRs: median run time down 28.6%, output tokens down 16.6%, similar completion. | Moderate. Conflicts with the row above on cost |
| **Curated skills** | [SkillsBench](https://arxiv.org/abs/2602.12670): pass rate 33.9% to 50.5%. Three or fewer focused modules beat exhaustive bundles. In the first version, software tasks gained only about 4.5 points, and self-written skills lost about 1.3. **[S]** for the last sentence | Good overall, weak for software |
| `llms.txt` | No controlled study of agent results found. [A secondary review](https://discoveredlabs.com/blog/does-llms-txt-work-agent-facing-files-evidence) (updated 2026-12-10) cites Ahrefs: 97% of valid files got no request in May 2026. | None |
| MCP docs server | Vendor tests are positive. One [independent test on the ZK framework](https://dzone.com/articles/testing-context7-with-zk-documentation) fell from 73.8% to 59%. **[S]** No neutral study found. | Weak and mixed |
| Full docs alone | [PriCoder](https://arxiv.org/abs/2603.15159) (2026-03): the correct API docs lifted an 8B model only from 8.1% to 13.1%. | Small model only |
| Retrieval | NovelAPIBench: retrieval cost 17 to 24 points against given docs. | Moderate |
| Tool schemas | [Pilot](https://arxiv.org/abs/2603.13404): schemas cut interface errors, not semantic errors. One small model. | Weak |

**How the `AGENTS.md` results fit together [I].** A tour of the repository does not help, because the agent can find that itself. A pointer to facts absent from training does help. So the file should hold the docs path, the version, the commands and the differences from Spring.

The Vercel line that worked was: "Prefer retrieval-led reasoning over pre-training-led reasoning". The wording was fragile: "explore the project first, then" the docs did better than docs first.

### 6.3 What Anthropic advises for tools and skills

- [Writing tools for agents](https://www.anthropic.com/research/writing-tools-for-agents) (2025-09-11): offer few tools for high-impact workflows, use clear namespaces, return only high-signal content, write errors that say what to do next, and test on held-out tasks.
- [New context rules](https://claude.dev/blog/the-new-rules-of-context-engineering-for-claude-5-generation-models/) (2026-07-24): put meaning in the interface through enums and expressive parameters. Prefer that to long examples in a prompt.
- [Skills](https://claude.dev/blog/lessons-from-building-claude-code-how-we-use-skills/) (2026-06-03): "Library and API reference" is the first skill category. It holds snippets plus gotchas.

These rules do not contradict NovelAPIBench. Anthropic removed examples of behaviour from a system prompt. The benchmark added examples of an unknown API. **[I]**

### 6.4 C++ evidence

| Finding | Source |
|---|---|
| **Code that compiles is often wrong.** On 200 real C and C++ CI errors, GPT-5 made 73% compile. Only 41% were semantically valid. | [ComBench](https://arxiv.org/abs/2603.27333) (2026-03) |
| **Structure fails even when tests pass.** Across 21 C++ maintainability cases, the average was 36.2% and the best 57.1%. Small steps scored 53.5%, multi-step work 20.6%. Dependency control was among the worst. | [NITR](https://arxiv.org/abs/2603.27745) |
| **Large C++ frameworks stay hard.** Unreal Engine 5, 110 tasks: best 46.4% pass@1. 43 tasks were solved by no one. | [GameEngineBench](https://arxiv.org/abs/2607.03525) |
| **C++ itself is well known to models.** It is in the strong group. Less popular frameworks fail more often than popular ones. | [Matthew effect](https://arxiv.org/abs/2509.23261) |
| Missing include or import was the most common C++ error class: 56.6%. **[S]** | [arXiv 2608.00661](https://arxiv.org/abs/2608.00661) |
| New frameworks, 11 of them: the best agent passed 34.2%. Invented or misused API calls were about a third of failures. | [KoCo-Bench](https://arxiv.org/abs/2601.13240) (2026-01) |

Compiler output can now be machine-readable:

- [GCC 15](https://gcc.gnu.org/gcc-15/changes.html) writes text and SARIF together with `-fdiagnostics-add-output=sarif`.
- [GCC 16](https://gcc.gnu.org/gcc-16/changes.html) prints template errors as an indented hierarchy by default.
- [Clang](https://clang.llvm.org/docs/UsersManual.html) has `-fdiagnostics-format=sarif`, which its manual calls unstable.

Jarred Sumner, on why Bun chose Rust: "Compiler errors are a better feedback loop than a style guide." He says that C++ would still depend on style guides enforced in review ([Bun](https://bun.com/blog/bun-in-rust)). **[I]** This counts against us. We must turn the style guide into compile errors, through concepts, `static_assert`, deleted overloads and clang-tidy checks.

Not found: a study that isolates compiler message quality, or that tests agents on templates, concepts or modules, or that compares Rust with C++ under one setup.

### 6.5 Design rules for the libraries [I]

Each rule applies the evidence above. None has been tested on a C++ framework.

| Rule | Basis |
|---|---|
| Sketch the user programs before the header. Freeze them as examples that CI compiles and runs. | 6.1, NovelAPIBench |
| Give each intent one obvious call. Do not ship two styles for one job. | 64% interface-caused excess code |
| Use Spring's names only where the behaviour matches. Pick a new name where it differs. | Agents search for names they expect. A false friend will mislead them. |
| One include per module, plus one umbrella header. | Missing includes are the top C++ error class |
| Constrain templates with concepts. Fail in the user's line, with a sentence that says what to write instead. | Anthropic on actionable errors. Bun on compile errors |
| Give every framework error a stable code, for example `CFG-0012`, with cause, fix and local doc path. | Spring Tools diagnostics (section 7) |
| Validate configuration before start, with "did you mean". | Same |
| Ship machine-readable metadata: components, routes, configuration keys, versions. | Same |
| Install the docs with the package, matched to the version. | Next.js, Vercel |
| Offer a CLI with stable JSON output for every query. Put MCP on top of it. | **[I]** Any agent with a shell can use a CLI |
| Turn structural rules into checks that fail the build. | NITR |
| Print few lines on success. Put errors on one line. | Carlini |

---

## 7. How frameworks serve agents today

| Framework | Shipped features | Measured effect |
|---|---|---|
| **Spring** ([Spring Tools 5.5, 2026-12-17](https://spring.io/blog/2026/12/17/spring-tools-for-all-your-agents)) | Plugin for Claude Code, Codex, Copilot CLI and OpenCode. A standalone language server over MCP that needs no IDE. It indexes beans and routes **before the application starts**. 27 tools, ten skills, a reviewer agent and 76 diagnostic playbooks. Stable codes such as `PROP_UNKNOWN_PROPERTY` ("Did you mean ...") map to fix playbooks. CI checks that each diagnostic has a playbook. | None published |
| **Next.js** ([guide](https://nextjs.org/docs/app/guides/ai-agents)) | Docs bundled in the package since 16.2. A managed `AGENTS.md` block since 16.3, rewritten by `next dev`. A development MCP server with compile errors. Browser errors forwarded to the terminal. A lock file with process ID, port and URL. `next upgrade --agent`. `.md` pages. | **Yes, in public.** See section 9 |
| **Laravel Boost** ([docs](https://laravel.com/docs/13.x/boost)) | `boost:install` writes guidelines for the **installed versions**. MCP tools for schema, logs, last error and docs. Search over more than 17,000 doc pieces by version. **Third-party packages can ship their own guidelines and skills.** | Not found |
| **Angular** ([guide](https://angular.dev/ai/develop-with-ai)) | Instruction files, skills, a CLI MCP server. [Web Codegen Scorer](https://github.com/angular/web-codegen-scorer) scores builds, runtime errors, accessibility and security. It also compares prompts and models. | The tool is public. No comparison found |
| **Svelte** ([docs](https://svelte.dev/docs/ai/overview)) | MCP server with docs and an **autofixer** built on static analysis. The prompt tells the agent to call it until no issue remains. Skills and a subagent. A [benchmark](https://github.com/sveltejs/ai) with an MCP on/off switch. | No figures found |

**What to copy [I]**

1. From Spring: a static model of the application with stable diagnostic codes. It is the closest to our domain.
2. From Next.js: docs in the package, a managed `AGENTS.md` block and public evals per release.
3. From Laravel: a rule that lets each starter ship its own agent guidance. This fits a library ecosystem.
4. From Svelte: a fixer that the agent calls until it reports nothing.

Claude Code also supports a [CLI hint](https://code.claude.com/docs/en/plugins/cli-hints): a tool can suggest its plugin on stderr. It works only for plugins in the official marketplace.

---

## 8. The cold start: a framework no model has seen

**The problem, from Anthropic:** "If a library didn't exist when the model was trained, it isn't in the weights." Docs in context steer one request only ([Hallie, 2026-07-07](https://claude.com/resources/articles/claude-model-and-effort-level-in-claude-code)). Popular frameworks succeed more often ([Matthew effect](https://arxiv.org/abs/2509.23261)).

| Measure | Why | Evidence |
|---|---|---|
| Examples for each task, found by task name | Agents copy the nearest example. | Strong |
| Short docs index that is always in context | An agent does not know what it does not know, and may never call a skill. | Good |
| Docs in the package, matched to the version | Removes search and version errors. | Good |
| A line that tells the agent to distrust memory | Next.js: "This is NOT the Next.js you know". | Good, wording fragile |
| A "differs from Spring" page | Our agents will bring Spring habits. | **[I]** |
| Familiar names where the meaning is the same | Agents search for expected names. | Moderate |
| Static checks with fixes | Catches invented keys, routes and beans in seconds. | In use at Spring and Svelte, unmeasured |
| Fresh-agent tests that change the library | The method of section 6.1. | Moderate |
| Skills for multi-step jobs: create, upgrade, diagnose | Vercel still advises skills for vertical workflows. | Moderate |
| Public repositories and examples | Later models may train on them. | **[I]**, slow, not under our control |

**What does not suffice.** Docs alone lift small models little. The best agent on new frameworks reached 34.2%. On full Next.js applications, the best model reaches 44% with docs provided, and Next.js is a famous framework.

**[I]** Spring knowledge is an asset and a trap. A model knows what `@Transactional` means. It will then assume proxy behaviour that C++ does not have.

---

## 9. Agent usability as a release gate

### 9.1 What published practice supports

- [Demystifying evals](https://www.anthropic.com/research/demystifying-evals-for-ai-agents) (2026-01-09): start with 20 to 50 tasks from real failures. Use deterministic graders for code. Run each trial in a clean environment. Read transcripts. A task that always fails is usually a broken task.
- Same post: report pass@k and pass^k. An agent that passes 75% of the time passes three times in a row only 42% of the time.
- [Eval design](https://claude.dev/blog/automating-eval-design-and-hillclimbing/) (2026-09-28): scores must rise with a stronger model and more effort. If they do not, suspect the tasks or the grader. Keep the best model well below 100%. Do not choose tasks only because today's model fails them.
- [Next.js evals](https://nextjs.org/evals.md) (updated 2026-12-22) is the working precedent. It uses a private suite, the same graders for each release, clean sandboxes and 95% Wilson intervals. A trial passes only if every check passes.

| Next.js full-application suite | Pass@1 (95% CI) | Mean cost per trial | Mean time |
|---|---|---|---|
| Fable 5.2 | 44% (31 to 58) | $6.60 | 23.1 min |
| Opus 5.6 | 42% (29 to 56) | $2.84 | 19.9 min |
| Sonnet 5.6 | 27% (17 to 41) | $1.48 | 16.7 min |
| Haiku 5.5 | 0% (0 to 7) | $0.22 | 8.4 min |

Its release series reads 16%, 11%, 20%, 18%, 18%, with overlapping intervals. **[I]** Even this team cannot yet prove that a release improved. A gate must detect regressions, not claim small gains.

- [`claude plugin eval`](https://code.claude.com/docs/en/plugin-evals) (v2.1.269 or later) runs cases with and without a plugin, three times by default, and reports the difference. It has no custom-code grader. Use it to test whether our skill triggers. Use our own harness to compile and run C++. **[I]**

### 9.2 Proposed gate [I]

**Tasks.** Start with 40. Grow to 100. Keep a public set for tuning and a private set for the gate.

| Tier | Example | Share |
|---|---|---|
| 1. One API | Bind a configuration struct with validation | 25% |
| 2. Feature | Add a REST resource with persistence and tests | 30% |
| 3. Diagnose | Fix a wrong configuration key, a missing component or a dependency cycle | 20% |
| 4. Upgrade | Move an application from version N-1 to N | 10% |
| 5. Full application | Service with HTTP, database, security, metrics and container image | 15% |

**Conditions**

| Arm | What the agent gets | What it shows |
|---|---|---|
| A. Shipped | The package exactly as users install it | The gated number |
| B. No docs | Headers and binaries only | Value of the docs |
| C. Previous release | Version N-1, on tasks valid for both | The regression baseline |
| D. Alternative | Plain C++ libraries, or another C++ framework | Whether the framework earns its place |
| E. Spring Boot | The same task in Java | A ceiling for a known framework |

Run A and C for each release. Run B, D and E each quarter.

**Environment.** One container image with a pinned compiler, a warm build cache and no internet. One attempt with no human help. Use at least three agents: one strong, one mid-tier and one from another vendor. The mid-tier result is the most sensitive, because strong models saturate on easy tasks.

**Graders, in order**

1. The project configures and compiles with warnings as errors.
2. Hidden behaviour tests pass against the running service.
3. Address, undefined-behaviour and thread sanitizers report nothing.
4. Structural checks pass: no bypass of the framework, no banned pattern, dependency direction intact.
5. No test or check file was changed.

A trial passes only if all five pass.

**Metrics**

| Metric | Use |
|---|---|
| pass@1 with 95% Wilson interval | Main gate |
| pass^3 | Reliability |
| Simplicity ratio against the reference solution | Finds rigid interfaces |
| Invented symbols and keys per trial | Finds names that agents expect |
| Lines that rebuild a shipped feature | Finds hidden features |
| Compile attempts until the first green build | Measures error quality |
| Tokens, cost and time per **passed** task | Efficiency |
| Share of trials that opened the docs | Finds weak discovery |

**Gate rule**

- Block if A falls below C and the 95% interval of the paired difference excludes zero.
- Block if any task in the regression set fails. That set holds tasks that passed in every trial for two releases.
- Block if invented symbols or cost per passed task rise by more than 20%. The 20% is a starting value to calibrate.
- Do not set an absolute pass target until two releases supply a baseline.

**Sample size.** At a true rate of 70%, 100 tasks with 3 trials give an interval of about 65% to 75%. That treats the trials as independent. Trials of the same task are related, so the real interval is wider. Resample by task, not by trial.

**Cost, rough.** 300 trials at the Next.js mean of $2.84 for Opus 5.6 cost about $850. Our cost per trial is unknown: C++ builds may add turns.

**Before you trust it**

- Run the reference solution. It must pass.
- Run solutions with planted faults. They must fail.
- Check that the order is strong model, mid-tier model, small model.
- Run the grader twice on one output. The verdict must not change.
- Read ten transcripts per release.

**What a failure produces.** Each failed trial becomes one of four changes: a better name, a better error, a new example, or a repaired task. More prompt text is the last choice.

---

## 10. Recommended build setup [I]

This section is my proposal. It draws on sections 1 to 5.

### 10.1 Order of work

| Phase | Agents | Output | Gate |
|---|---|---|---|
| 0. Specs | One lead session plus research subagents | Behaviour specs from Spring's documents, module graph, non-goals | A human approves |
| 1. Oracle | 2 or 3, separate from later implementers | Acceptance tests, a Spring Boot reference application, a harness that sends the same requests to both | Tests pass on Spring and fail on planted faults |
| 2. Contracts | One strong design agent, one critic | Public headers, concepts, error codes, 10 to 15 user sketches per module | Sketches type-check. Fresh agents can use them. A human signs the headers |
| 3. Thin slice | One agent | Container, configuration, HTTP, one database call, health check, container image | End to end green. Footprint and build time measured. **Discard the code if the design was wrong** |
| 4. Core | 3 to 5 worktree agents, one module each | Core modules | CI, one fresh review, human review of core |
| 5. Starters | Dynamic workflow over a queue of modules | Starter modules from the proven template | The same gate, automated. A human samples |
| 6. Hardening | Specialists: duplicates, performance, API critic, docs | Fewer lines, better errors | The gate of section 9 |

Only phase 5 suits dozens of agents. Phases 2 and 3 suit one mind.

### 10.2 The pieces

| Piece | Choice |
|---|---|
| Host | Linux containers or WSL2, one container per agent. Shared compiler cache. A cap on parallel compile jobs. |
| Isolation | One worktree and one branch per agent. Ban `git stash`, `git reset --hard` and force push. |
| Task state | `features.json`, one entry per behaviour, `passes: false` at the start. CI flips the flag, not the agent. |
| Claims | One file or row per task. The claim expires. |
| Check | One `scripts/check.sh`. The fast tier runs in the Stop hook. The full tier runs in CI on two compilers with sanitizers. |
| Protected files | Specs, acceptance tests, public headers, CI, `CODEOWNERS`, lint rules. Deny edits locally **and** require an owner in CI. |
| Review | One fresh reviewer that sees the diff and the spec. Cap at three rounds. Then a human decides. |
| Shared decisions | One owner per question. A short decision record, linked from the code. |
| Lessons | A repeated fault becomes a lint rule or a compile error first. A line in `CLAUDE.md` is the fallback. |
| Budgets | `--max-turns` and `--max-budget-usd` on each unattended run. |

### 10.3 Main risk

**Agents can satisfy every check and still build the wrong framework.** The Messages API port passed about 98% of its tests while three quarters of production inputs differed. That team had a live system to compare against. For a C++ API we have none.

The controls are phases 1 to 3 and the human signature on headers. They cost time early, which will feel slow next to the agents' speed.

### 10.4 Other risks

| Risk | Sign | Control |
|---|---|---|
| The core serializes work, as the kernel did in the compiler case. | Several agents edit the same header. | Freeze contracts. Keep 3 to 5 agents until modules separate. |
| C++ builds dominate time. | Agents wait on compiles. | Small modules, precompiled or modular headers, cache, fast test tier. |
| Tests are weakened. | Assertion count falls. | Protected files, planted-fault runs, assertion diff in CI. |
| Memory and thread faults pass tests. | Failures that come and go. | Sanitizers in every full run, fuzzing for parsers. |
| Spring is copied where C++ needs another form. | Reflection emulated at run time. | "Differs from Spring" decision per module. |
| Models change monthly. | A rule stops helping. | Review the harness at each model release. Remove one part at a time and measure. |
| Cost runs away. | Review loops, retries. | Round caps, budgets, cost per merged feature. |

### 10.5 Questions for the interrogation phase

1. Who signs the public headers, and how many hours a week can that person give?
2. Which Spring behaviours are in the contract, and which are out?
3. What monthly token budget applies? The precedents cost from $1,339 to $165,000.
4. Which compilers and standard libraries must pass from the first day?
5. Will users extend the framework in ways that forbid flat, one-call APIs?
6. Which other coding agents must we support besides Claude Code?

---

## 11. Not found and not verified

**Not found**

- A software-engineering comparison of one agent and many at equal token budget.
- A controlled study of `llms.txt` and agent results.
- Measured effects for the Spring, Laravel, Angular or Svelte agent features.
- A study of agents on C++ templates, concepts or modules, or on compiler message quality.
- A public case of agents that built a new C++ framework of this size.

**Read only in part or at second hand**

- X threads: read through a mirror, not on X.
- arXiv 2604.02460, arXiv 2608.00661, the ZK test, and the version-1 figures of SkillsBench: search summaries only.
- The Ahrefs figure on `llms.txt`: secondary page only.
- LibraryDesignBench: main sections and Appendix I. I did not run its code.
- Prices: from the skill table of 2026-12-10. Recheck before you budget.

**Conflicts between sources**

| Topic | Conflict | Handling |
|---|---|---|
| Plan mode | Core advice in January 2026. Dropped by the same author by December 2026. | Keep written specs. Do not mandate the mode. |
| Cost of `AGENTS.md` | ETH Zurich: at least 20% more for generated files. Lulla et al.: less time and fewer tokens. | Keep it short. Measure ours. |
| Number of reviewers | Claude Code team: one tuned reviewer. Bun: two. Cursor: several different lenses. | One by default. Add a different lens for security and concurrency. |
| Gate on each commit | Anthropic: yes. Cursor: slows large swarms. | Yes, because we run few agents. |
| Role split | Anthropic article: split by context. Cursor: planner and worker trees work. | Few module owners with one lead. |
