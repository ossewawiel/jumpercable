# D-73. How do migrations run?

Proposed 2026-12-29 by the designer of issue #1, stage 1. Not closed: only the owner closes a decision.

DATA-06 says: migrations apply once, in the order of their versions, under a lock that holds across replicas. DATA-07 says: a migration that
was edited after it ran stops the start.

- **The proposal.** `jumper::starters::migrate` in `main` is all that a user writes. At the start, in the phase `resources`, the library reads
  the SQL files of `jumper.flyway.locations`, takes a lock in the database, compares the files with the table of what ran, and applies each
  new file in a transaction of its own. The header has a starter, eight codes, and the rules as a comment. It has no class and no call.
- **The files are Flyway's versioned migrations.** `V<version>__<description>.sql`, with Flyway's order of versions. The
  documentation of [Flyway](https://github.com/flyway/flyway) describes them. timewarp has one such file, and a folder that Flyway used
  works here unchanged.
- **The table and the checksum are Flyway's too.** The library reads and writes `flyway_schema_history`, and counts the checksum of a file as
  Flyway does. *Why:* the user that this project is for has a Spring service and a database that Flyway brought to its version. With a
  table of our own, the first start of the rebuilt service would try version 1 again, on tables that are there. With Flyway's table it
  goes on where Flyway stopped, and Flyway can go on after it. "A true swap" is the theme of 0.2.
  *The cost:* the builder must match the layout of that table and that checksum exactly, from Flyway's public description, and the judge
  needs one more scenario: a database that the Spring probe migrated, started with ours. *Not promised:* a Flyway program and a
  Jumpercable program that start at the same moment. Each waits for its own lock unless the builder finds that one lock serves both.
  *The other way:* a table `jumper_schema_history` with a checksum of our choice. It is simpler to build. A user then moves a database
  over by hand, once, and can never go back.
- **Everything is checked before anything is applied.** A file that ran and has changed, a file that ran and is gone, and a new file below
  the highest version that ran each stop the start, and no file of that start is applied. The probe asks for exactly this. Flyway's own
  default is the same for all three †.
- **The fault names the version and the file,** as details. A changed file also has both checksums.
- **The lock is one connection that holds a named lock of the database** (D-72), for the whole run. The second program waits, and then
  finds nothing to do. A program that dies gives the lock back with its connection. The wait has no limit of its own: the first program
  may need minutes for a large table. It logs a line every 10 seconds while it waits.
- **The keys.** `jumper.flyway.enabled` and `jumper.flyway.locations`, which mean what Spring Boot's keys mean (D-39), with one difference: a
  location is a folder on the disk. `filesystem:` before a path is read. `classpath:`, Spring's default, is a fault that says so: a C++
  program has no such place. The default is `db/migration`, from the working folder.
- **A folder that is not there stops the start.** Flyway only warns †. *Why:* a relative path depends on where the program was started. A
  program that starts with no table, because it looked in the wrong folder, fails at its first request.
- **Every `.sql` file in the folder must be a versioned migration.** Flyway skips a file whose name does not fit †. A file `v2_orders.sql`
  that is skipped without a word is a table that is missing in production.
- **No word in a file is replaced.** Flyway replaces `${name}` by default †. A file that uses it fails here in the database.
- **`check()` needs no database (CLI-02).** It finds a folder that is not there, a wrong name and two files of one version.
- **When it runs.** In the phase `resources`, after the pool. So every start function of the application sees the tables, and the port
  opens after them (D-43, D-64).

## Does jumper-migrate handle untrusted input or a secret in a new way?

It is not on the list of D-09. It holds no secret: it uses the pool. But it brings one thing that no other module has: **text that is not
in the code reaches the database.** The files run with every right of the application's database user, and whoever can write the folder
can change the database at the next start. That is the same trust as in the program itself, and Flyway has it too. The header says it
under "Rules". The owner should read that paragraph, though no signature is asked.

- **Not in 0.1:** repeatable and undo migrations, callbacks, a baseline for a database that has tables and no history, several schemas,
  a command that only reports, and files inside the program. Each is a setting or a kind of file more, and none changes what is here.
- **The cost if we are wrong.** Flyway changes its table or its checksum in a later version. Then the library reads both layouts.
- **What would reopen it.** The owner's answer below. A judge that uses Liquibase.
- **The question for the owner.** *Does jumper-migrate keep its record in Flyway's own table, with Flyway's checksum?* *Recommended:* yes.
  *The cost if wrong:* work for the builder that no judge of 0.1 needs, and a promise to follow another project's format.
- **Rows for the map:** the place of the files; a folder that is not there; a file whose name does not fit; `${name}`; what is not in 0.1.
- **Where it shows:** `<jumper/migrate/migrate.hpp>`, `examples/test-against-a-database.cpp`.
