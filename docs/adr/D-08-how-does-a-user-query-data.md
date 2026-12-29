# D-08. How does a user query data?

Closed 2026-12-24.

- **The owner's words:** "this depends if we want to follow the java way with hibernate jql etc. for now B then C"
- **It means** plain SQL kept in files or named constants first. One command tries every query against a real test database. A small safe
  helper covers optional filters. A typed query builder follows.
- **Order:** plain SQL in 0.1, the check in 0.2, the builder in 1.1. The builder moves earlier if the port in 0.3 shows the need.
- **Left open on purpose:** a Hibernate-style layer with its own query language. `00-vision.md` keeps it out of scope today. The owner decides
  before the programme for 1.2 is written.
- **A cost to know:** most of the open-source judges use Spring Data JPA. Until such a layer exists, their data access is rewritten as SQL.
