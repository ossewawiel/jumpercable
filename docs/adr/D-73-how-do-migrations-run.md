# D-73. How do migrations run?

Proposed 2026-12-29 by the designer of issue #1, stage 1.
Changed again the same day, after a critic, two newcomers and a fact checker tried the headers: the changes carry the word *Review*.
The facts behind them are in `docs/research/08-data-access-facts.md`, cited here as 08 with the number of a row.
Closed in part on 2026-12-29: only the points directly under the owner's answer. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-29:** "Yes to all the questions", to eight questions with a recommendation each, and to the signature of the headers of jumper-sql.

- jumper-migrate uses Flyway's own table and rules, so that an existing database can move over.

The rest of this record is the proposal. Only the points above are decided.

DATA-06 says: migrations apply once, in the order of their versions, under a lock that holds across replicas. DATA-07 says: a migration that
was edited after it ran stops the start.

- **The proposal.** `jumper::starters::migrate` in `main` is all that a user writes. At the start, in the phase `resources`, the library reads
  the SQL files of `jumper.flyway.locations`, takes a lock in the database, compares the files with the table of what ran, and applies each
  new file in a transaction of its own. The header has a starter, one class without a call, nine codes, and the rules as a comment.
- **The files are Flyway's versioned migrations.** `V<version>__<description>.sql`, with Flyway's order of versions (08, F-1, F-2). The
  documentation of [Flyway](https://github.com/flyway/flyway) describes them. timewarp has one such file.
  *Review:* the first version said that a folder that Flyway used works here unchanged. That holds for a folder of versioned SQL files,
  and not for what Flyway does more. The sentence is gone. The header has a list, "Where this differs from Flyway", and the library
  refuses each thing on that list aloud.
- **The table, the checksum and the lock are Flyway's too.** *Why:* the user that this project is for has a Spring service and a database
  that Flyway brought to its version. With a table of our own, the first start of the rebuilt service would try version 1 again, on
  tables that are there. With Flyway's table it goes on where Flyway stopped, and Flyway can go on after it. "A true swap" is the theme
  of 0.2. *The other way:* a table `jumper_schema_history` with a checksum of our choice. It is simpler to build. A user then moves a
  database over by hand, once, and can never go back.

## Review: what "Flyway's table" means, rule by rule

The first version promised the table "from Flyway's public description". The fact checker read Flyway's code instead (08, section 2), and
the promise is kept only when every rule below is met. Each one is in the header, so the builder and a reader see the same promise.

| Rule | What the library does | 08 |
|---|---|---|
| The checksum | CRC-32 over the lines of the file, each as UTF-8, without its line end, and without a byte order mark at the start. Stored as a number of 32 bits with a sign | F-7, F-8 |
| A version | Compared number by number, so `1`, `1.0` and `001` are one version. Stored as the name of the file has it, with `.` between the numbers | F-2 |
| A row | The next rank, the description with spaces for underscores, the type `SQL`, the path from the folder, the user of the database, the time in milliseconds | F-3, F-5 |
| The table | Made as Flyway makes it, when it is not there. A table with other columns stops the start | F-3 |
| The lock | A lock of the session with Flyway's number for the table: 77431708279161 plus Java's hash of `"<schema>"."flyway_schema_history"`. Flyway's default is a lock of a transaction on the same number, and the two keep each other out. So a Flyway and this library never migrate one database at one moment | F-9, F-10 |
| Rows of other types | `SCHEMA` and a row without a version are passed over. `BASELINE` and `SQL_BASELINE` cover every version up to their own. `JDBC` is a version that ran, and needs no file. `DELETE` cancels the earlier row of its version. Any other type stops the start | F-6 |
| A row that says "failed" | Stops the start | F-16 |
| A version above every file of the folder | Left alone, as Flyway's default does. So an older program starts on a newer database | F-16 |

No row is ever changed or removed. *The cost:* the builder must match these rules exactly, and the judge needs one more scenario: a
database that the Spring probe migrated, started with ours, and the other way round.

## Review: where the library differs from Flyway

| Flyway | Here | Why |
|---|---|---|
| A location that is not there: it goes on (08, F-15) | The start stops, and the fault gives the whole path that was looked at | A relative path depends on where the program was started. A program that starts with no table fails at its first request |
| A `.sql` file whose name does not fit: passed over (F-15) | The start stops | `v2_orders.sql` that is skipped without a word is a table that is missing in production |
| Repeatable, undo and baseline files, callbacks | The start stops | Not in 0.1. A file that is passed over is work that does not happen |
| `${name}` is replaced, and a name without a value stops Flyway (F-17) | A file that is about to run and holds `${` stops the start. A file that ran is compared by its checksum alone | No word is replaced in 0.1, so a new file with `${` would run with the wrong text. A file that Flyway ran with its replacing switched off can never change again, so a fault for it would lock that folder out for ever |
| Settings for one script, in a `.sql.conf` file | Such a file stops the start | Not read in 0.1 |
| The file and its row are saved one after the other, on two connections, by default (F-12) | One transaction on one connection | A crash between the two saves leaves a change without its row. Here it cannot |
| A file with `create index concurrently` runs outside a transaction (F-13) | The statement fails in the database, and the start stops | 0.1 has no way to run a file outside a transaction |
| A file that ends its transaction itself | The start stops when the file has run, with `why` as `transaction`. What the file did before that stays, without a row | The library sets a savepoint before the file and releases it after. The release fails when the transaction of the savepoint is gone, also when the file began another one after its `commit` (08, section 5). The state of the session alone would miss that second case. The library cannot undo what was saved |

*Not checked:* the row of Flyway for a file that failed outside a transaction (08, F-14), because 0.1 runs no file outside one.

## The rest

- **Everything is checked before anything is applied.** A file that ran and has changed, a file that ran and is gone, a new file below
  the highest version that ran, and a row that says "failed" each stop the start, and no file of that start is applied. The probe asks
  for exactly this. Flyway's default stops for each (08, F-16).
- **The fault names the version and the file,** as details. A changed file also has both checksums.
- **Review: a program that waits for the lock ends.** The first version waited with no limit. A request to stop waits for the end of the
  start, as `jumper::run` says, so a replica that waited could not be stopped in order. Now the library tries once a second, 50 times,
  as Flyway does (08, F-10), and logs a line every 10 seconds. Then the start fails with `JUMPER-MIGRATE-0009`.
  *The cost:* a migration that takes longer than 50 seconds makes the other replicas fail their start, and whatever runs them starts
  them again. Flyway has the same limit. *Not solved here:* a stop within a second. It needs a start function that can see a request to
  stop, which is a need of `app.hpp` (D-74, section 2). A setting for the number of tries is left out (D-74).
- **Review: the start order has a name.** The first version said "before every start function of the application". That was false for a
  component whose start function runs in the phase `resources` too, and such a component had nothing to name. Now `jumper::Migrations` is
  a component of the starter, and its start function applies the migrations. A component that takes a `jumper::Migrations&` comes after
  it, by the need alone: `container.hpp` shows that line already. A start function in the phase `application`, which is the default,
  needs nothing. The class has no call in 0.1. Sketch 9 has both cases.
- **The settings of the session are put back before each file, and before its row.** A file can change its session: a line that
  empties the search path makes the insert into the table of the library fail, and the `create table` of the next file too (08,
  section 5). Flyway restores the role and the schema before each file (08, F-20). So the library puts the settings back as they were
  after the login, at both places. It must not lose the lock while it does: on PostgreSQL `reset all` keeps a lock of the session, and
  `discard all` drops it (08, section 5). There it sends `set session authorization default`, `reset role` and `reset all`, because
  `reset all` leaves a role as it is. Then it sets the four settings of the driver again, because `reset all` goes back to what `PGTZ` and
  `PGDATESTYLE` gave (D-72). The first of the three statements was read in the server's source and not seen to work: the builder tests it. That is text of jumper-migrate, for the database that it runs on, as the statement that makes
  the table is. After the run the connection goes back to the pool like every kept one (D-70).
- **The keys.** `jumper.flyway.enabled` and `jumper.flyway.locations`, which mean what Spring Boot's keys mean (D-39; 08, F-18), with one
  difference: a location is a folder on the disk. `filesystem:` before a path is read. `classpath:`, Spring's default, is a fault that says
  so: a C++ program has no such place. The default is `db/migration`, from the working folder, as the probe has it.
- **`check()` needs no database (CLI-02).** It finds a folder that is not there, a file that 0.1 does not run by its name, and two files of
  one version. It does not look for `${`: only the table tells which file is about to run.

## Does jumper-migrate handle untrusted input or a secret in a new way?

It is not on the list of D-09. It holds no secret: it uses the pool. But it brings one thing that no other module has: **text that is not
in the code reaches the database.** The files run with every right of the application's database user, and whoever can write the folder
can change the database at the next start. That is the same trust as in the program itself, and Flyway has it too. The header says it
under "Rules". The owner should read that paragraph, though no signature is asked.

- **Not in 0.1:** repeatable and undo migrations, callbacks, placeholders, settings for one script, a file outside a transaction, a
  baseline for a database that has tables and no history, several schemas, a command that only reports, files inside the program, and
  a database that cannot undo a change to a table. Each is a setting or a kind of file more, and none changes what is here.
- **The cost if we are wrong.** Flyway changes its table, its checksum or its lock in a later version. Then the library reads both.
- **What would reopen it.** A judge that uses Liquibase.
- **The question that the owner answered on 2026-12-29, as recommended.** *Does jumper-migrate keep its record in Flyway's own table, with Flyway's checksum and Flyway's lock?*
  *Recommended:* yes. The rules are known now, and they are eight. *The cost if wrong:* work for the builder that no judge of 0.1 needs,
  and a promise to follow another project's format.
- **Rows for the map:** the place of the files; a folder that is not there; a file whose name does not fit; `${name}`; the file and its
  row; a file outside a transaction; what is not in 0.1.
- **Where it shows:** `<jumper/migrate/migrate.hpp>`, `examples/test-against-a-database.cpp`, sketch 9.
