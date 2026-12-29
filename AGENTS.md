# Jumpercable

C++ libraries that give C++ services what Spring Boot gives Java services. User code builds as C++20, and the library's own sources use
C++23. Jumpercable is the Spring Boot part of the Jumper family. Coding agents are the first users.

**Phase: towards 0.1.** The owner approved the plan on 2026-12-24. `docs/releases/0.1/programme.md` gives the steps and their gates. Work
one step at a time: a step starts when the step before it has passed its gate.

- A task is a GitHub issue. Its status lives there and nowhere else (`docs/spec/06-agents-as-builders.md`, section 8).
- One issue, one branch, one pull request. Never commit to `main` directly after the first commit.
- Leave your pull request open. Only the owner's main session merges, after green checks and a fresh review, by moving `main`
  forward to the reviewed commit (BD-16).
- First thing in a job, here or in the cloud: put the label `started` on its issue.
- A pull request from outside is for the owner. Never merge one, and never run its code on the owner's machine (BD-16).
- `scripts/check.sh fast` is the check. With no GCC 14 or newer, run `scripts/lane.sh gcc-15 bash scripts/check.sh fast`, which needs Docker.

- Start at `docs/spec/README.md`. It gives the reading order, the terms and which file wins.
- `docs/brief.original.md` holds the owner's words. Never edit it.
- `docs/research/` is evidence. Cite it by file and section. Marks such as [I], [O], [S] and † show weaker claims, so carry
  the mark along when you quote one.
- `docs/research/checks/` holds throwaway test programs behind the measured claims. Never build on them.
- Only the owner closes a decision. The owner signs the risky public headers, and a fresh agent reviews the rest (D-09). A recommendation in the spec is not a decision.
- Private code, names and data never enter this repository. What it tests with is public (BD-14).
- Use the terms in `docs/spec/README.md`. Say "component", not "bean". Every public name starts with `jumper` (D-14).
- Spring's documented behaviour is the default. A difference needs a row in `docs/spec/01-spring-map.md`.
- Never paste Spring documentation or code. Paraphrase and link. Never put "Spring" in a name, namespace or package.
- Write in short, active sentences. State the mechanism, then the consequence. No filler.
