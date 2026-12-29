# The database probe

A small program that exists only to be judged on how it uses PostgreSQL. `reference/` holds it in Spring. A Jumpercable version must do the
same, and `tests/acceptance/database.py` compares the two. `scenarios.json` lists what the judge does, and `answers.json` what Spring did.

## Settings

The judge passes these as arguments, `--key=value`. `names` in `scenarios.json` holds each program's own key, and the text that goes before a value.

| Setting | Value |
|---|---|
| `port` | Where the program listens, on 127.0.0.1 |
| `database` | Host, port and database: `127.0.0.1:5432/judge_1` |
| `user`, `password` | The login |
| `migrations` | A folder of migrations, relative to the working folder |
| `pool-size` | The most connections in the pool. Once ready, the program has no connection outside its pool |
| `pool-wait` | How long a request waits for a free connection, in milliseconds. Not always given |

## At the start

The program applies the files `V<version>__<name>.sql` from the folder, and becomes ready after that. A version is numbers with `_` between them.
`V1_10` comes after `V1_2`, and `V10` after `V2`. A file can hold several statements, and runs in one transaction.

- Each version runs once per database, also when two programs start at the same moment. The one that finds the lock taken waits until the
  migrations are done, and only then becomes ready.
- An applied file whose content has changed stops the start. So does a new file with a lower version than one that is applied.
- The report of a failed start names the version, and the program ends with a code other than 0. No other file of that start is applied.
- The judge looks for the version in all output. So the program prints the versions of files nowhere else.

## Tables

`tables` in `scenarios.json` is the migration of every scenario that brings none of its own: `account` with two rows, and `entry`, whose
`account_id` refers to `account`.

## Routes

`GET /actuator/health/readiness` answers 200 when the program is ready. Before that it answers 503, or the port is still closed.

**`GET /rows/<select>`** maps each row to a struct with the fields `id`, `name`, `balance`, `openedAt` and `active`. It answers with a JSON list.
`id` is a number, `active` is true or false, and `name` is a text.
`balance` is a text with two decimals. `openedAt` is a text in UTC such as `2026-01-02T03:04:05Z`, or null. The rows are ordered by `id`.

| Select | Columns |
|---|---|
| `whole` | `id`, `name`, `balance`, `opened_at`, `active` |
| `other-order` | `active`, `opened_at`, `name as extra`, `balance`, `name`, `id`. The struct has no field for `extra` |
| `missing-column` | As `whole`, without `opened_at` |
| `mistyped-column` | As `whole`, with `'soon' as opened_at` |

**`POST /run/<work>`** answers `done`.

| Work | What it does |
|---|---|
| `nothing` | `select 1` |
| `duplicate-key` | Inserts an account with the id 1, which exists |
| `broken-reference` | Inserts an entry for account 99, which does not exist |
| `one-then-two` | In one transaction: adds 1 to the balance of account 1, sleeps 0.7 seconds, adds 1 to account 2 |
| `two-then-one` | The same, with account 2 first |
| `read-then-write` | In one serializable transaction: sums all balances, sleeps 0.7 seconds, adds 1 to account 1 |
| `too-slow` | `pg_sleep(5)` with a limit of 1 second |
| `hold` | `pg_sleep(6)` |

Every sleep is a `pg_sleep` in the database. The program never repeats failed work by itself.

**An error** is status 500 with `{"kind", "code", "text"}`: the framework's own name for the kind of error, the SQLSTATE that PostgreSQL gave or null,
and every text that belongs to the error. When no connection is free, the text states the size of the pool and how many connections are in use.

## What a Jumpercable version still needs from step 4

- Its own row under `names` in `scenarios.json`.
- Its names for the kinds of error in `KINDS`, and a reader for its pool report in `POOL`, both in `database.py`.

## Planted faults

The variable `PLANT` names one entry of `planted` in `scenarios.json`, and the reference then breaks it. A Jumpercable version does not need this.
