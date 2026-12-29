# D-33. Is GraphQL part of the first releases?

Closed 2026-12-24.

- **The owner's words:** "B for now but we will have to eventually build our own lib if needed, we can copy from spring boot the good
  stuff to add"
- **It means** a read-only GraphQL module as an optional add-on, built for proof 2 on cppgraphqlgen. One query is tried first.
- **Our own engine comes later, if it is needed.** The triggers are changes and live updates that the library cannot carry, or a library
  that stops being maintained. No type of the library appears in our public headers (P-08), so it can be replaced.
- **"Copy" means behaviour.** Spring for GraphQL's documented behaviour is the model. Its code and its documentation text are not copied.
