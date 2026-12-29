# D-29. Where do the building agents run?

Closed 2026-12-24.

- **The owner's words:** "what about cloud. we can run the linux builds there as well testing locally and in github for windows builds"
- **It means** three places, each with its own job:

| Place | Job |
|---|---|
| Claude's cloud | Agents write code and build it on Linux. One repository per session, so that the repository's hooks and deny rules load |
| The owner's machine | Testing: the comparison with the Spring original, footprint and speed. |
| GitHub | Windows builds and tests. **The lead's addition:** the final Linux check runs there too, so that no agent is the only judge of its own work |

- **Facts, read 2026-12-24** in the Claude Code documentation: a cloud machine has 4 virtual CPUs, 16 GB of memory and 30 GB of disk, on
  Ubuntu 24.04. GCC, Clang, CMake, Docker and PostgreSQL are installed. The machine has no charge of its own, but the work counts against
  the plan's limits. It clones from GitHub.
- **First cloud test, 2026-12-26:** one of three parts passed. The guard refused a forbidden edit. The compiler lane failed, because the machine
  has Docker but nothing starts it, and its own compiler is GCC 13. The stop hook refused, and Claude Code let the agent stop all the same: it
  takes the words "No such file" in a stop hook's error text for a missing script.
- **What changed after it:** a start hook installs GCC 14 on a cloud machine, `scripts/lane.sh` starts Docker there, and the stop hook answers in
  JSON, which Claude Code always obeys. The hook now also checks work that is already committed, because the cloud machine has a stop hook of
  its own that asks an agent to commit and push.
- **Second cloud test, 2026-12-26:** five of six parts passed. The start hook installs GCC 14, and `scripts/check.sh fast` takes 1.6 seconds. The
  stop hook sends an agent back, also for a missing header, and also inside a worktree. The compiler lane failed: the machine's network
  rules block Debian's package server. A container also does not trust the certificate of the machine's network gateway.
- **What changed after it:** Docker itself fetches CMake and Ninja for the lane from PyPI, pinned by checksum. A trial in the cloud built all
  three lanes and passed the full check in 11 to 19 seconds each, with Docker already running, so the lane fits the five-minute limit.
- **Still to check:** the merged lane in a new cloud session. GCC 15 comes only through the lane.
