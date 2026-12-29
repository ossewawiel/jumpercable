# 08. Facts behind the data headers: Flyway, HikariCP, PostgreSQL, Spring JDBC

Research date: 2026-12-29. The headers of jumper-sql, jumper-postgres and jumper-migrate rest on these facts (records D-67 to D-74).

**How to read this file**

- A row with a reference was read at that link: source code at a release tag, or official documentation. A fact checker read them, or
  one of the reviewers who tried the headers. The designer of the headers read only the lines behind P-2, P-3 and P-4.
- **[PG]** marks a statement that a reviewer ran on PostgreSQL 19.0, built as WebAssembly (the package `@electric-sql/pglite` 0.6.4), in
  one session, with declared parameter types. It was not run on a server, and not through PostgreSQL's client library.
- **†** marks a claim from memory that nobody checked.
- **From the code only:** nobody ran Flyway, Spring, HikariCP or PostgreSQL's client library for this file. A behaviour that is read from
  code can differ when it runs.
- References are at the end.

## 1. Versions that were read

| Spring Boot | Flyway | HikariCP | PostgreSQL JDBC driver | Spring Framework |
|---|---|---|---|---|
| 3.5.16 | 11.7.2 | 6.3.3 | 42.7.11 | 6.2.19 |
| 4.0.11 | 11.14.1 | 7.0.2 | 42.7.15 | 7.0.12 |
| 4.1.4 | 12.4.0 | 7.0.2 | | 7.0.12 |
| 4.2.1 | 12.11.0 | 7.1.0 | 42.7.15 | 7.1.1 |

The pins come from Spring Boot's own list of versions [B0]. Flyway was read at 12.11.0, with the main points checked in 11.7.2. Spring's JDBC
code was read at 7.0.12 and compared with 6.2.19. Spring Framework 7.1.1 was not read. PostgreSQL was read at 18.7, with spot checks in
17 and 19.0.

## 2. Flyway

| # | Fact | Ref |
|---|---|---|
| F-1 | A versioned migration is `V<version>__<description>.sql`. The `V` must be a capital, and the ending may be in any case. A `_` in the version counts as a `.`. The description may be empty, so `V1.sql` is read | F1, F2 |
| F-2 | The parts of a version are compared as whole numbers of any size, and zeros at the end do not count: `1`, `1.0` and `001` are one version. The table keeps the version as it was written, with `.` between the parts. Underscores in the description become spaces | F1, F2 |
| F-3 | The table on PostgreSQL has the columns `installed_rank` (integer, not null), `version` (text of 50), `description` (200, not null), `type` (20, not null), `script` (1000, not null), `checksum` (integer), `installed_by` (100, not null), `installed_on` (a timestamp without a zone, default now), `execution_time` (integer, not null) and `success` (boolean, not null). The primary key is on `installed_rank`, and there is an index on `success`. No index makes `version` unique | F3 |
| F-4 | On MariaDB the table has the same names and lengths. Its physical types were not checked on a server † | F4 |
| F-5 | A new row gets the last rank plus one. `script` is the path from the location. `installed_by` is a configured name, or the user of the database. `execution_time` is in milliseconds | F5, F6 |
| F-6 | Rows of other types exist: `SCHEMA` (rank 0, no version, written when Flyway made the schema), `BASELINE` (version `1` by default), `DELETE` (written by `repair`: a new row that marks an earlier one as removed, and the earlier row stays), `JDBC` and `SQL_BASELINE` | F5, F6 |
| F-7 | The checksum is CRC-32. The file is read as text, UTF-8 by default, line by line. A byte order mark at the start is dropped. Each line goes into the sum as UTF-8, without its line end. So the kind of line end, a last line end and empty lines do not change it. A space at the end of a line does | F7 |
| F-8 | The stored number is the CRC-32 as a number of 32 bits with a sign. A versioned file is summed before placeholders are replaced | F7, F8 |
| F-9 | The lock on PostgreSQL is an advisory lock. Its number is 77431708279161 (the letters "Flyway" as a number) plus Java's `String.hashCode` of the table's name with its schema, both in double quotes. For `"public"."flyway_schema_history"` it is 77433833903597 | F9, F10 |
| F-10 | By default Flyway takes that lock for one transaction, with `pg_try_advisory_xact_lock`, and tries again every second, 50 times. With `flyway.postgresql.transactional.lock=false` it takes a lock of the session. A lock of a session and a lock of a transaction on one number keep each other out | F9, F10 |
| F-11 | The lock on MariaDB is `GET_LOCK` with the name `Flyway-` and the hash of the table's name with its database. It belongs to the session | F11, F12 |
| F-12 | With the default lock on PostgreSQL, the migration runs on a second connection, and the row is written on the connection that holds the lock. The migration is saved first, and the row after it. So the two are not one transaction. With the lock of the session there is one connection and one transaction. **From the code only** | F13, F14 |
| F-13 | Flyway finds `create index concurrently` and `drop index concurrently` in a file, and runs that file outside a transaction. Its documentation says to use the lock of the session for it | F14, F15 |
| F-14 | A migration that fails inside a transaction leaves no row. One that fails outside a transaction leaves a row with `success` as false. **From the code only:** with the default lock that row may be undone too | F9, F13 |
| F-15 | A location that is not there does not stop Flyway. A file whose name does not fit is passed over | F16, F17 |
| F-16 | These stop a start by default: a new file with a version below the highest that ran, a file that ran and is gone, a checksum that differs, a row with `success` as false, and two files of one version. One case of a file that is gone does not stop it: a version above every file that is there | F18, F19, F20 |
| F-17 | Placeholders `${name}` are replaced by default, and one without a value stops the start | F18, F20 |
| F-18 | Spring Boot's keys are `spring.flyway.enabled` (true) and `spring.flyway.locations` (`classpath:db/migration`). `classpath:` and `filesystem:` are the two prefixes, and a location without one is on the classpath | B1, F21 |
| F-19 | From Spring Boot 4 on, Flyway needs the starter `spring-boot-starter-flyway`. The two keys and their defaults did not change | B1, B2 |
| F-20 | Before each migration Flyway restores the role of the connection and sets its schema again. **From the code only** | F13 |

## 3. HikariCP

| # | Fact | Ref |
|---|---|---|
| H-1 | `maximumPoolSize` is 10, and at least 1. `connectionTimeout` is 30 seconds, and at least 250 milliseconds. `idleTimeout` is 10 minutes, and counts only when `minimumIdle` is below the maximum. `minimumIdle` is the maximum by default. `maxLifetime` is 30 minutes. The same in 6.3.3, 7.0.2 and 7.1.0 | H1 |
| H-2 | One connection is opened when the pool is made, and the caller waits for it. The others are opened in the background. With Spring Boot's way of configuring it, the pool is made at the first request for a connection | H2, H3, B3 |
| H-3 | An exhausted pool throws an exception whose text has the name of the pool, the time waited, and four numbers: total, active, idle and waiting | H2 |
| H-4 | Spring Boot's keys are `spring.datasource.url`, `.username`, `.password` and `spring.datasource.hikari.*` | B3 |

## 4. PostgreSQL and its client library

| # | Fact | Ref |
|---|---|---|
| P-1 | `sslmode` is `prefer` by default, in the client library and in the JDBC driver | P1, P2 |
| P-2 | The client library takes any way of login by default, also a request for the password as plain text. The parameter `require_auth` limits the ways, and a `!` before a way refuses it. The value `none` asks that the server sends no challenge at all | P11 |
| P-3 | A parameter with an empty value counts as not given. A parameter that is not given is filled from its variable of the environment, and then from a built-in default. The password file is read when no password is given | P11, P12 |
| P-4 | `sslrootcert` takes the word `system` for the certificates of the operating system | P11 |
| P-5 | The codes: `23505` unique, `23503` foreign key, `40P01` deadlock, `40001` serialization failure, `57014` a cancelled statement (a user's cancel and a statement timeout alike), `55P03` a lock that is not available (a lock timeout, and `nowait`), `25P02` a failed transaction, `25P03` a session closed for an idle transaction, `57P01` to `57P03` a shutdown or a server that cannot take connections | P3, P4 |
| P-6 | From PostgreSQL 18 on, a row that is removed or changed against a `restrict` rule is reported as `23001`, and no longer as `23503` | P5 |
| P-7 | The first line of an error can hold a value of the statement: the message for a text that is no number repeats the text | P6 |
| P-8 | The client library has a cancel request that does not block, from version 17 on. It opens a connection of its own to the server | P7 |
| P-9 | A cancel request names a server process, and no statement. A process that waits for a command passes it over. A process that runs another statement by then cancels that one. The documentation of the protocol says only that a late request may do nothing: the rest is **from the code only**. The blocking cancel call of the client library waits until the server has closed the cancel connection, for this reason | P4, P8, P13 |
| P-10 | A `commit` in a failed transaction is no error. The server undoes the transaction, and its answer names `ROLLBACK`. The JDBC driver returns from `commit()` normally: version 42.2.11 threw there, and 42.2.12 took that back | P9, P10 |
| P-11 | An advisory lock keeps out the sessions of one database, and not those of another database on the same server | P14 |
| P-12 | The client library takes a text value in the text format up to its first zero byte, whatever length is given | P15 |

A reviewer read the next rows in the source of PostgreSQL, in the branch `REL_18_STABLE`, on 2026-12-29. A line number is the line of that
day. **From the code only.**

| # | Fact | Where |
|---|---|---|
| P-13 | When the parameters of a connection are given as an array, an empty value counts as not given, and the variable of the environment applies. In a connection string, `password=''` stays empty and wins over `PGPASSWORD` | `src/interfaces/libpq/fe-connect.c`, line 6524 |
| P-14 | For an empty password the library reads the password file, unless the parameter `passfile` names a file that is not there | `fe-connect.c`, line 1429 |
| P-15 | The library reads the service that `PGSERVICE` names whenever the program names no service. An empty name is looked up too. A service that is not there fails the connection. A value that the program names wins over the service | `fe-connect.c`, lines 5945 to 6010 |
| P-16 | The library adds `PGDATESTYLE` and `PGTZ` to the start of a connection by itself, after `options`. No parameter switches that off. `PGGEQO` is the third variable of that kind † | `src/interfaces/libpq/fe-protocol3.c`, lines 2480 and 2494 to 2501 |
| P-17 | The server applies `options` first and the other settings of the start after it, with the same rank, so the later one holds | `src/backend/utils/init/postinit.c`, lines 1255 to 1299 |
| P-18 | `reset all`, and so `discard all`, goes back to the value of the start of the connection | `src/backend/utils/misc/guc.c`, line 3701 |
| P-19 | `sslrootcert=system` works with `sslmode=verify-full` alone. The four settings `TimeZone`, `DateStyle`, `client_encoding` and `standard_conforming_strings` are reported to the client whenever they change | `fe-connect.c`, line 1866; the flag `GUC_REPORT` in the server's table of settings |

## 5. Measured on PostgreSQL [PG]

Each line was run as section "How to read this file" says. A type in brackets is the declared type of the value.

**Whole numbers**

- With a value declared `bigint`, these fail with `42883`: `current_date - $1`, `make_interval(days => $1)`, `left(x, $1)`,
  `substring(x from 1 for $1)`, `lpad(x, $1, '0')`, `round(n, $1)`, `ntile($1)`, `lag(x, $1)` and `'[1,2]'::jsonb -> $1`.
- With `bigint` these work: `limit $1 offset $2`, `id = $1` on an `integer` column, an insert into `integer` and `smallint` columns,
  `$1 * interval '1 day'`, `generate_series(1, $1)` and `numeric - $1`.
- With `integer`, `current_date - $1` and `make_interval(days => $1)` work.
- `$1 * $2` with two `integer` values of 100000 fails with `22003`. With two `bigint` values it gives 10000000000.

**Texts and nulls**

- A value declared `text` goes into `varchar` and compares with `char`.
- A `text` value is refused for a `uuid`, `numeric`, enum, `jsonb` and `date` column, with `42804` on an update and `42883` in a comparison.
- `$1::uuid` with the text `abc` fails with `22P02`. A text of eight characters into `varchar(5)` fails with `22001`.
- `($1 is null or col = $1)` works with a null that is declared `text`, and fails with `42P08` for a null with no type.
- `order by $1` with a text value sorts by nothing, and gives no error.
- A text with a zero byte, sent in the binary format, fails with `22021`.
- `id = any($1, $2)` fails with `42601`.

**Results**

- `sum` of a `bigint` column, `avg` of an `integer` column and `extract(year from ...)` give `numeric`. `sum` of an `integer` column gives `bigint`.
- The double 123456789012345.67, cast to `numeric`, is 123456789012346.
- `pg_sleep(0)` gives one column of the type `void`.
- A comment inside a comment is one comment: `select 1 /* a /* b */ $1 */` runs.
- Two statements in one text with values fail with `42601`.

**The time zone of the session**

- A `timestamptz` value of `2010-09-07T00:00:00Z`, with the session in `America/New_York`, is stored in a `date` column as
  `2010-09-06`, and `where d = $1` finds no row for the day `2010-09-07`. With the session in `UTC` it finds the row.
- With the session in `Africa/Johannesburg`, `2026-01-01T12:00:00Z` is stored in a `timestamp` column as `2026-01-01 14:00:00`.
- With `DateStyle` as `SQL, DMY`, `d::text` gives `07/09/2010`.

**Transactions**

- `begin`, an insert, an insert that fails with `23505`, `commit`: the `commit` gives no error, and the table has no row.
- After a failure in a transaction, the next statement fails with `25P02`.
- `create index concurrently` and `vacuum` fail with `25001` inside a transaction.
- A text with `create table m1; commit; create table m2; select 1/0;`, sent inside a transaction: `m1` stays, `m2` does not.
- A procedure that inserts, commits and then fails leaves its row.

**A second run, the same day, on the same PostgreSQL**

- These codes begin with `22` and came from the statement and not from a value of a caller: `22012` for a division by zero, `22003` for
  `$1 * 2` with an `integer` of 2000000000, `2201E` for a logarithm of zero, `22011` for a negative length, `2200H` for a sequence at its end.
- A double of 2.5 goes into a `smallint` column as 2, and 3.5 as 4.
- With a value declared `bigint`, these fail too: `split_part`, `chr`, `substr`, `make_date` and `get_byte`.
- After a failure in a transaction, `rollback to savepoint` makes the transaction take statements again. `abort` and `end` are taken
  as `rollback` and `commit`.
- After a `commit` that fails by itself, no transaction is open.
- `discard all` drops settings, advisory locks, temporary tables and prepared statements. Inside a transaction it fails with `25001`.
- `reset all` keeps an advisory lock of the session.
- After `set_config('search_path', '', false)`, an insert into a table that is named without its schema fails with `42P01`, and a
  `create table` without a schema fails with `3F000`.
- A savepoint, then a text with `commit; begin;` in it, then `release savepoint`: the release fails with `3B001`. The session reports
  an open transaction all the while.

**What stays on a session**

- After `select pg_advisory_lock(7)` the session holds the lock, until it gives it back or ends.
- After `select set_config('search_path', '', false)`, a statement that names a table without its schema fails with `42P01`.

## 6. Spring's JDBC client

| # | Fact | Ref |
|---|---|---|
| S-1 | `JdbcClient` has `sql`, `param`, `paramSource`, `query`, `single`, `optional`, `list` and `update`, in 6.2 and in 7.0 | S1 |
| S-2 | `single` throws for no row and for several, and for a null value. `optional` is empty for no row and for a null value, and throws for several | S2 |
| S-3 | A row mapped to a class: a column without a property is passed over. A property with setters and no column keeps its default. A parameter of a constructor or a record with no column throws. A name such as `last_name` matches `lastName`, and letters are compared without their case as the last try | S3 |
| S-4 | An empty collection for `in (:ids)` becomes `in ()`, which PostgreSQL refuses | S4 |
| S-5 | A value whose name the text does not hold is passed over. A name without a value throws. When no value at all is given, the text goes to the database with its names in it | S1, S4 |
| S-6 | Since 6.0 the default translation of an error goes by the SQLSTATE. With PostgreSQL: `23505` is `DuplicateKeyException`. `23503` and `23001` are `DataIntegrityViolationException`. `40001` is `CannotAcquireLockException`. `40P01` is `PessimisticLockingFailureException`. `57014` is `QueryTimeoutException`. Codes that begin with `08`, and `57P01` to `57P03`, are `DataAccessResourceFailureException`. `55P03`, `25P02` and `25P03` are `UncategorizedSQLException`. Codes that begin with `22` are a `DataIntegrityViolationException` † | S5, S6 |

## 7. Not checked

- Nothing was run against Flyway, HikariCP, Spring or PostgreSQL's client library. Test on a real server: the order of the two saves
  in F-12, the row of F-14, a late cancel (P-9), and what the client library reports for the `commit` of P-10.
- The measurements of section 5 ran in one session. No race, no deadlock and no wait for a lock between two connections was run.
- MariaDB: only the lock (F-11) and the table (F-4) were read, and nothing was run.
- Flyway's settings for one script (`.sql.conf`), its repeatable and undo migrations and its grouping of migrations were read in part.
- The open source of Flyway was read, and not the program that its vendor publishes.
- † The last sentence of S-6, about the codes that begin with `22`, is from memory.

## References

- B0 https://github.com/spring-projects/spring-boot (`platform/spring-boot-dependencies/build.gradle` at each tag)
- B1 https://github.com/spring-projects/spring-boot/tree/v4.2.1/module/spring-boot-flyway
- B2 https://github.com/spring-projects/spring-boot/wiki/Spring-Boot-4.0-Migration-Guide
- B3 https://github.com/spring-projects/spring-boot/tree/v4.2.1/module/spring-boot-jdbc
- F1 https://github.com/flyway/flyway/blob/flyway-12.11.0/flyway-core/src/main/java/org/flywaydb/core/internal/resource/ResourceNameParser.java
- F2 https://github.com/flyway/flyway/blob/flyway-12.11.0/flyway-core/src/main/java/org/flywaydb/core/api/MigrationVersion.java
- F3 https://github.com/flyway/flyway/blob/flyway-12.11.0/flyway-database/flyway-database-postgresql/src/main/java/org/flywaydb/database/postgresql/PostgreSQLDatabase.java
- F4 https://github.com/flyway/flyway/blob/flyway-12.11.0/flyway-database/flyway-mysql/src/main/java/org/flywaydb/database/mysql/MySQLDatabase.java
- F5 https://github.com/flyway/flyway/blob/flyway-12.11.0/flyway-core/src/main/java/org/flywaydb/core/internal/schemahistory/JdbcTableSchemaHistory.java
- F6 https://github.com/flyway/flyway/blob/flyway-12.11.0/flyway-core/src/main/java/org/flywaydb/core/api/CoreMigrationType.java
- F7 https://github.com/flyway/flyway/blob/flyway-12.11.0/flyway-core/src/main/java/org/flywaydb/core/internal/resolver/ChecksumCalculator.java
- F8 https://github.com/flyway/flyway/blob/flyway-12.11.0/flyway-core/src/main/java/org/flywaydb/core/internal/resolver/sql/SqlMigrationResolver.java
- F9 https://github.com/flyway/flyway/blob/flyway-12.11.0/flyway-database/flyway-database-postgresql/src/main/java/org/flywaydb/database/postgresql/PostgreSQLAdvisoryLockTemplate.java
- F10 https://github.com/flyway/flyway/blob/flyway-12.11.0/flyway-database/flyway-database-postgresql/src/main/java/org/flywaydb/database/postgresql/PostgreSQLConnection.java
- F11 https://github.com/flyway/flyway/blob/flyway-12.11.0/flyway-database/flyway-mysql/src/main/java/org/flywaydb/database/mysql/MySQLNamedLockTemplate.java
- F12 https://github.com/flyway/flyway/blob/flyway-12.11.0/flyway-database/flyway-mysql/src/main/java/org/flywaydb/database/mysql/MySQLConnection.java
- F13 https://github.com/flyway/flyway/blob/flyway-12.11.0/flyway-core/src/main/java/org/flywaydb/core/internal/command/DbMigrate.java
- F14 https://github.com/flyway/flyway/blob/flyway-12.11.0/flyway-core/src/main/java/org/flywaydb/core/internal/database/base/Database.java
- F15 https://github.com/flyway/flyway/blob/flyway-12.11.0/flyway-database/flyway-database-postgresql/src/main/java/org/flywaydb/database/postgresql/PostgreSQLParser.java
- F16 https://github.com/flyway/flyway/blob/flyway-12.11.0/flyway-core/src/main/java/org/flywaydb/core/internal/scanner/filesystem/FileSystemScanner.java
- F17 https://github.com/flyway/flyway/blob/flyway-12.11.0/flyway-core/src/main/java/org/flywaydb/core/internal/resource/ResourceNameValidator.java
- F18 https://github.com/flyway/flyway/blob/flyway-12.11.0/flyway-core/src/main/java/org/flywaydb/core/internal/configuration/models/FlywayModel.java
- F19 https://github.com/flyway/flyway/blob/flyway-12.11.0/flyway-core/src/main/java/org/flywaydb/core/internal/info/MigrationInfoImpl.java
- F20 https://github.com/flyway/flyway/blob/flyway-12.11.0/flyway-core/src/main/java/org/flywaydb/core/internal/parser/PlaceholderReplacingReader.java
- F21 https://github.com/flyway/flyway/blob/flyway-12.11.0/flyway-core/src/main/java/org/flywaydb/core/api/locations/LocationParser.java
- H1 https://github.com/brettwooldridge/HikariCP/blob/HikariCP-7.0.2/src/main/java/com/zaxxer/hikari/HikariConfig.java
- H2 https://github.com/brettwooldridge/HikariCP/blob/HikariCP-7.0.2/src/main/java/com/zaxxer/hikari/pool/HikariPool.java
- H3 https://github.com/brettwooldridge/HikariCP/blob/HikariCP-7.0.2/src/main/java/com/zaxxer/hikari/HikariDataSource.java
- P1 https://www.postgresql.org/docs/18/libpq-connect.html
- P2 https://github.com/pgjdbc/pgjdbc/blob/REL42.7.15/pgjdbc/src/main/java/org/postgresql/jdbc/SslMode.java
- P3 https://github.com/postgres/postgres/blob/REL_18_7/src/backend/utils/errcodes.txt
- P4 https://github.com/postgres/postgres/blob/REL_18_7/src/backend/tcop/postgres.c
- P5 https://github.com/postgres/postgres/blob/REL_18_7/src/backend/utils/adt/ri_triggers.c
- P6 https://github.com/postgres/postgres/blob/REL_18_7/src/backend/utils/adt/numutils.c
- P7 https://www.postgresql.org/docs/17/libpq-cancel.html
- P8 https://www.postgresql.org/docs/18/protocol-flow.html
- P9 https://github.com/postgres/postgres/blob/REL_18_7/src/backend/tcop/utility.c
- P10 https://github.com/pgjdbc/pgjdbc/blob/REL42.7.15/CHANGELOG.md
- P11 https://www.postgresql.org/docs/17/libpq-connect.html
- P12 https://www.postgresql.org/docs/17/libpq-envars.html
- P13 https://github.com/postgres/postgres/blob/REL_18_7/src/interfaces/libpq/fe-cancel.c
- P14 https://www.postgresql.org/docs/17/view-pg-locks.html
- P15 https://www.postgresql.org/docs/17/libpq-exec.html
- S1 https://github.com/spring-projects/spring-framework/blob/v7.0.12/spring-jdbc/src/main/java/org/springframework/jdbc/core/simple/DefaultJdbcClient.java
- S2 https://github.com/spring-projects/spring-framework/blob/v7.0.12/spring-jdbc/src/main/java/org/springframework/jdbc/core/simple/JdbcClient.java
- S3 https://github.com/spring-projects/spring-framework/blob/v7.0.12/spring-jdbc/src/main/java/org/springframework/jdbc/core/SimplePropertyRowMapper.java
- S4 https://github.com/spring-projects/spring-framework/blob/v7.0.12/spring-jdbc/src/main/java/org/springframework/jdbc/core/namedparam/NamedParameterUtils.java
- S5 https://github.com/spring-projects/spring-framework/blob/v7.0.12/spring-jdbc/src/main/java/org/springframework/jdbc/support/SQLExceptionSubclassTranslator.java
- S6 https://github.com/spring-projects/spring-framework/blob/v7.0.12/spring-jdbc/src/main/java/org/springframework/jdbc/support/SQLStateSQLExceptionTranslator.java
