# D-30. What does asynchronous code look like to a user?

Closed 2026-12-24.

- **The owner's words:** "yes option D"
- **It means** plain calls by default, and `co_await` where it is needed. A plain handler runs on its own thread from a limited pool. An
  awaiting handler runs on the event loops.
- **The rule for agents:** write plain code. Use `co_await` only for an endpoint that holds many connections open or waits on slow services.
- **It costs** two forms of every client that waits, and tests for both. This is the one agreed exception to AG-02.
- **Release order:** the plain form comes first. The awaiting form is designed at the same time, so it can follow without a redesign.
