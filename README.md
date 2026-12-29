# Jumpercable

C++ libraries that give a C++ service what Spring Boot gives a Java service: wiring, configuration, HTTP, SQL, health, metrics and
tests that work together. Coding agents are the first users.

**Status:** nothing to use yet. The specification is written, and the work towards release 0.1 has started.

| You want | Go to |
|---|---|
| What it is and why | [docs/spec/00-vision.md](docs/spec/00-vision.md) |
| The road to 1.0 | [docs/spec/09-roadmap.md](docs/spec/09-roadmap.md) |
| What is being done now | [docs/releases/0.1/programme.md](docs/releases/0.1/programme.md) and the open issues |
| The rules for agents | [AGENTS.md](AGENTS.md) |

## Check the code

With Docker, on any system:

```
scripts/lane.sh gcc-15
```

The other lanes are `gcc-14` and `clang-21`. On Windows, `scripts/check.sh` needs Visual Studio 2026 and CMake 4.2 or newer.

## If you use Claude Code

Read `.claude/settings.json` before you trust this folder. Its hooks refuse edits to a few protected files, and need Python 3.9 for
that. When an agent stops, they run the fast check, which can build the code or start Docker. On a machine in Claude's cloud, a start hook
installs a compiler.

## Numbers in the files

This repository began on 2026-12-29 as one commit, from a private one. Files written up to that day name issues, jobs, pull requests and
commits of that private repository. Those numbers tell when something was decided, and mean nothing in the list of issues here.

## Licence

Apache-2.0 with the LLVM exception (D-17): see [LICENSE](LICENSE). [NOTICE](NOTICE) names the data that comes from another project.

Jumpercable is not connected to the Spring project or its owners. Spring is a trademark of its owner.
