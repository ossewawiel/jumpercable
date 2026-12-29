# Acceptance tests

The Spring original supplies the right answers. A person or agent that writes code judged here never edits this folder (BD-02).

| Judge | What it judges |
|---|---|
| `compare.py` | The answers of a real service, timewarp |
| `lifecycle.py` | How a program reads its settings, starts, reports and stops |
| `database.py` | How a program uses PostgreSQL: rows, kinds of error, the pool and migrations |

`harness.py` holds what the last two share.

## timewarp

| File | Content |
|---|---|
| `timewarp/requests.json` | 125 requests in a fixed order, the versions of the original, the two modes, and the values that change in each run |
| `timewarp/answers/default.json` | Status, headers and body from the original with its author's settings |
| `timewarp/answers/problem-details.json` | The same, with Spring's own switch for `application/problem+json` turned on. **A port is compared with this one** (D-36) |
| `record.py` | Starts the original and its database in containers and stores its answers |
| `compare.py` | Sends the requests to the original and to a candidate, and reports each difference by contract |
| `test_compare.py` | Shows `compare.py` good and faulty ports. Runs in a second, without Docker |

```
python tests/acceptance/compare.py <original> <candidate> --databases <container> <container>
python tests/acceptance/compare.py stored <candidate> --databases <container>     compare with the stored answers
python tests/acceptance/compare.py --prove <timewarp folder>                      show that planted faults are reported
python tests/acceptance/record.py --source <timewarp folder>                      record again
python tests/acceptance/record.py --source <timewarp folder> --check              compare the original with its stored answers
```

An address looks like `127.0.0.1:8080`. Before a comparison:

1. Start each program on its own empty PostgreSQL container, with database, user and password `timewarp`.
2. Give the original the settings of `modes.problem-details` in `requests.json`. `compare.py` stops if it does not give its stored answers.
3. Wait until the program is ready, then insert the rows of `prepare` in `requests.json`. `compare.py` refuses a database with other rows.
4. A port must give up on a lost database within 10 seconds, because the scripts wait no longer for an answer.

The last four requests need a lost database, so `compare.py` stops the database containers that you name. To compare two copies of the
original, add `--same-program`. Without it, Spring fails the cases where a port must differ from it.

Each run takes about one minute. Run one at a time, because `record.py` and `--prove` start three or four copies of
the original. The original is built from the named commit, so the timewarp folder does not change. The PostgreSQL image is
fixed too. The Java image is not, because the author's Dockerfile names it by a moving tag, so the script reports a different Java.

A run that is killed leaves containers behind. Remove them with `docker rm -f -v $(docker ps -aq --filter name=jumper-record)` and
`docker network rm $(docker network ls -q --filter name=jumper-record)`.

**Rules**

- The requests share one database, so their order is part of the test.
- A recording counts only when two fresh copies of the original give equal answers.
- `requests.json` names each value that may differ, with its form and the reason. A value of another form is kept and fails the comparison.
- The answers are what the original does, also where it looks wrong. Never edit them by hand.
- A contract on a case says which rule the request touches. It does not say that the answer is an error.

## What counts as equal

| Part | Rule |
|---|---|
| Status | Equal |
| Headers | Equal, except those that only say how the answer travels. The order inside `Allow` and `Accept` is free |
| timewarp's own bodies | Equal as text. timewarp fixes the order of its members and the form of its numbers, such as `8.0` |
| Problem documents, health, log levels and metrics | Equal as JSON values. The order of members is free |
| `detail` in a problem document | Must be there. A port uses its own words, but does not tell the caller about files, types, SQL or servers. The script finds the usual forms, not every type name |

**Where a port must differ from Spring.** `stricter` in `requests.json` lists the cases where Spring does not send `application/problem+json`,
even with its switch on. There a port keeps Spring's status and sends only the standard members. `detail` may be left out or repeat the title,
so nothing from inside the program can leak.

**Where a port may differ from Spring.** `stricter_answers` in `requests.json` gives four cases one more right answer, with its rule and the
reason. The owner agreed to each (D-66, section 4). A port gives the answer above or this one, checked in full, and nothing between the two.

| Case | Also right |
|---|---|
| `route-path-parameter` | 400 as a problem without `instance`: a `;` in a path is refused |
| `events-database-refuses` | 400 as a problem: `\u0000` in a JSON text is refused. The other right answer is 500 as a problem, not Spring's older body |
| `employee-object-for-text` | The same problem, with `errors`: one entry, with `field` `name` and `rule` `text` |
| `employee-new-accept-xml-again` | 201 with the employee, but only when `employee-new-accept-xml` was answered 406 |

The requests share one database, so a stricter answer could change a later one. These four change none. The employee `E-025` is there after
the last case in both ways. The refused event is stored in neither. Its batch holds nothing else, and the original counts nothing for it.

**Which contract is blamed.** A wrong status or `Allow` header counts against the behaviour, such as WEB-06. A wrong format counts against
WEB-05. The correlation id is timewarp's own feature, and an extra header such as `Server` comes from a library. Both are reported under
`timewarp`, not under a contract. One thing in a header does count against WEB-05: an error whose header tells the caller about files, types, SQL
or servers. The script looks for the same forms as in `detail`, in every case and in every header that differs from the original. The usual text
of `Server`, such as `name/1.2.3 (Linux)`, is no leak. A whole address counts as one, also in `Link` or `Via`.

**Readiness.** With its database gone, timewarp still says that it is ready. Spring leaves a database out of readiness unless the program adds
it, and timewarp does not. A port of timewarp must do the same (OPS-01).

## What these requests cannot judge

`not_judged` in `requests.json` lists by contract what no judge covers, and `compare.py` prints it after each run. The scripts also cannot see:

- a body that a server wrongly sends after a HEAD request or with a 204
- whether a time or a generated id is right. They check only its form

## The probe program

`lifecycle.py` starts a small program with chosen files, variables and arguments, watches it from outside and stops it.
`probe/PROBE.md` describes that program, and `probe/reference/` holds it in Spring.

```
python tests/acceptance/lifecycle.py --reference             the Spring reference must give its stored answers
python tests/acceptance/lifecycle.py --reference --prove     every scenario must notice its planted faults
python tests/acceptance/lifecycle.py --reference --record    store its answers. Two runs must agree
python tests/acceptance/lifecycle.py --program "<command>" --kind <kind> --metadata <file>     judge another program
```

The reference runs in a container. Another program runs directly, on Windows or Linux. Each run has its own working folder, so write every path
after the first word of the command in full. A normal run takes half a minute.

Two scenarios judge events (APP-07). They do not look at the order of the listeners, because there a port differs from Spring (D-40, D-44).

`stricter` in `probe/scenarios.json` lists where a port must differ from Spring: it ends with 0 after a stop request, where Java ends with 143
(APP-02), also after an event. On Windows the stop request is Ctrl+Break.

## The database probe

`database.py` works like `lifecycle.py`, with the same options except `--metadata`. `database-probe/PROBE.md` describes its program.

```
python tests/acceptance/database.py --reference             the Spring reference must give its stored answers
python tests/acceptance/database.py --reference --prove     every scenario must notice its planted faults
python tests/acceptance/database.py --program "<command>" --kind <kind>     judge another program
```

The reference and its PostgreSQL share one container. For another program, the judge starts PostgreSQL in a container and stops it at the end.
Every scenario gets a database of its own. A normal run takes about half a minute for the reference.

`stricter` lists where a port must do more than Spring: an error about a column names the column and the field (DATA-02).

## The score

`features.json` says which contracts of 0.1 are proven. The run on GitHub writes it after each merge, and nothing else may. A contract is
proven when every judge that tests it finds no difference, and no `not_judged` line names it. So a line there lists only what no judge covers.
Remove it when a test covers that part.

```
python scripts/contracts.py                        list each contract without a test, or with a part untested
python scripts/contracts.py --base $(git merge-base HEAD origin/main)     and fail if a contract lost a judge, or if the score was edited
```

Compare with the commit where your branch began, as above. `origin/main` itself may hold a newer score, and then the script says that you edited it.

`judges.json` names each judge, its list of tests and the other files that it `uses`. The check fails, and there is no score, when a script or
file named there is gone, when a script runs nothing, or when the named list is not in its file. A new file in this folder needs a place under
`uses`, or `test_contracts.py` fails.

With `--base`, a line that starts with LOOK shows what may be weaker than before. That can be right, so the reviewer decides:

- a contract that left the list of 0.1, or that has fewer tests
- a gap that is no longer named
- a test that is gone, that has other content, or that runs in another order
- a judge's script, rule, stored answer or other file with other content

A test that moves to another judge always fails the check. The owner then decides whether to merge it.

Each judge writes its result for the score with `--result <file>`.
