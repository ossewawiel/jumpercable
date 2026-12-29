# D-05. How are components wired?

Closed 2026-12-24.

- **The owner's words:** "go with the list, add the generator later if needed"
- **It means** a registry. Each component has one line that names what it needs, and the compiler checks that line against the constructor.
  One check at startup, or `jumper check`, reports every missing, ambiguous or circular component together.
- **A generator may come later.** It would only write the same list, so no user code changes.
- **It rules out** scanning, and constructor inference as the way components are found.
