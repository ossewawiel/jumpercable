# Jumpercable specification

Status: **interrogated on 2026-12-24, plan approved the same day.** `docs/releases/0.1/programme.md` holds the work up to 0.1.

## Read in this order

| File | Answers |
|---|---|
| [00-vision.md](00-vision.md) | What it is, who it is for, what it is not, when to stop |
| [01-spring-map.md](01-spring-map.md) | What happens to each Spring feature: keep, change or drop |
| [02-architecture.md](02-architecture.md) | Principles, the five deciding mechanisms, modules by tier |
| [03-contracts.md](03-contracts.md) | Behaviour for release 1, one testable line each |
| [04-quality-targets.md](04-quality-targets.md) | Which measurable targets bind, and at which gate |
| [05-agents-as-users.md](05-agents-as-users.md) | How agents use the libraries, and the usability gate |
| [06-agents-as-builders.md](06-agents-as-builders.md) | Phases, roles, models, working rules |
| [07-open-decisions.md](07-open-decisions.md) | The index of closed decisions, what still waits for the owner, and the assumptions to attack |
| [08-toolchain.md](08-toolchain.md) | Compilers, wiring measurements, coroutine rules, build and packages |
| [09-roadmap.md](09-roadmap.md) | Releases, the service that proves each one, and what each release programme holds |

## Which file wins

1. `docs/brief.original.md`, the owner's words.
2. Closed decisions: the records in `docs/adr/`, indexed by `07-open-decisions.md`.
3. The other files in this folder.
4. `docs/research/`, which is evidence and not instruction. Its proposals bind only when this folder adopts them.

## Terms

| Term | Meaning |
|---|---|
| Jumper | The whole family, as Spring is |
| Jumpercable | The part of the family that does what Spring Boot does. Until more parts exist, also the name of this project |
| Component | An object the container builds and owns. Spring says "bean" |
| Module | A function that registers components, or the library that ships it |
| Starter | A link target that adds one capability with defaults |
| Condition | A rule that decides at startup whether a starter's component is used |
| Decorator | A callable that wraps another and keeps its signature |
| Context carrier | The object that carries identity, trace, deadline and cancellation through a request |
| Type description | Names, types, defaults and constraints of a struct's fields |
| Contract | One observable behaviour with an ID in `03-contracts.md` |
| Oracle | What judges a contract: Spring (S), a public standard (N) or our own reviewed test (J) |
| Reference service | The one application used for footprint, build time and comparison |
| Thin slice | The first end-to-end path, built by one agent, which may be thrown away |
| Owner | The human who approves decisions and signs the risky public headers |
