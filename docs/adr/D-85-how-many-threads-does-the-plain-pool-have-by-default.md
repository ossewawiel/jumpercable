# D-85. How many threads does the plain pool have by default?

Proposed 2027-01-02 by the designer of issue #26.
Closed 2027-01-02.

**The owner's answer, 2027-01-02:** "Yes merge it", to the question whether the owner signs all four parts of the header changes, with the new contract WEB-12, so that
pull request #28 can merge. Each part had a recommendation, its price, what speaks against it and the exact words.

- The pool has 20 threads for each processor, 200 at most, and a queue of 1000.
- The effect on health checks in section 3 is accepted for now. The second measurement records how long a queue lasts.

Where the text below says "proposal" or "recommended", that is what the owner decided. A claim with † is still from memory: check it before
somebody builds on it.

The figures are in `docs/releases/0.1/thin-slice.md`, section 8, cited here as TS with the name of the part. This is row 21 of section 2 there.

- **The question.** `async.hpp` gives the plain pool 200 threads and a queue of 100 (D-53: "Tomcat's number, taken as a start"). The header calls
  these numbers a proposal until the first measurements. The measurements are there.
- **What the numbers cost.** A thread that has run once keeps its memory until the stop. Each costs about 72 kB of the share and 96 to 112 kB of
  the peak (TS, "Where the memory goes"). A burst of requests makes the threads, and they stay.
- **What the queue of 100 costs.** When the database stops, at 1,000 requests a second, 200 threads and 100 places are full after about 300 ms.
  Every request after that gets 503 until the database goes on.

## 1. What was measured

One service, 1 CPU, 128 MiB, a database pool of 10, 1,000 requests a second. "The variant" is the same image with 20 threads and a queue of 1000.

| | 200 threads, queue 100 | 20 threads, queue 1000 | Where |
|---|---|---|---|
| `memory_peak`, ratio to Axum | 2.24 (1.54 to 2.91) | 1.10 (0.87 to 1.33) | TS, "The setting with 20 plain threads" |
| `memory_pss`, ratio to Axum | 1.80 (1.51 to 2.07) | 1.26 (1.14 to 1.37) | The same |
| CPU for each request, ratio to Axum | 1.49 | 1.41 | The same |
| Latency, 99th percentile, ms | 27.6 | 26.8 | The same |
| Refused in a database pause of 500 ms, of 12,000 | 235, 240 and 229 | none | TS, "When the database stops for a moment" |
| Refused in a pause of 1,000 ms, of 12,000 | 730, 741 and 732 | 20, 0 and 10 | The same |
| Refused at 2,000 requests a second, percent, three rounds | 24.7, 0, 0 | 13.7, 0, 0 | TS, "Above the rate of the test" |
| Refused at 3,000 requests a second, percent, three rounds | 68.0, 16.2, 19.3 | 24.3, 13.0, 18.0 | The same |
| 99th percentile at 1,500 a second, ms, three rounds | 83, 227, 24 | **480, 59, 21** | The same |
| 99th percentile at 2,000 a second, ms, three rounds | 296, 59, 43 | **1,093, 164, 37** | The same |
| 99th percentile at 3,000 a second, ms, three rounds | 778, 212, 204 | **1,907, 581, 553** | The same |
| Median at 3,000 a second, ms | 7 to 102 | **330 to 808** | The same |
| `memory_peak` at 3,000 a second, MiB, three rounds | 43.9, 38.2, 36.9 | 31.9, 36.5, 46.0 | The same |

The figures in bold speak against the variant. Section 2 says what they mean.

**What was not measured.** More than one CPU: every figure of this record is from one processor. A handler that is slow by itself. A rate below
1,000 a second with a long pause. The variant in the full run. Each number below for 2, 4 and more CPUs is a calculation from the figures for
one.

## 2. The options

| | Threads | Queue | What it gives | Its price |
|---|---|---|---|---|
| A | 200 | 100 | Spring's number. Nothing changes | Over STOP-1 in memory in each of the five sessions of the first look, and under it in the full run, at 1.34 and 1.39 times. A pause of 500 ms refuses 2 percent of the requests, and one of the ten full runs refused 1,397 of 60,000 |
| B | 20 | 1000 | What was measured | A server with 16 CPUs runs 20 plain requests at a time. Every such service must set the number |
| **C, recommended** | 20 for each CPU, at most 200 | 1000 | B on one CPU, and Spring's number from 10 CPUs on | A default that differs by machine. Measured on one CPU only |
| D | 50 for each CPU, at most 200 | 1000 | More room for handlers that block | About 50 threads for one CPU keep both memory figures below 1.5 times Axum by a calculation (TS, "Where the memory goes"). No run shows it |

**The recommendation is C.** `jumper.async.plain.threads` is 0 by default, and 0 means 20 for each processor that the program may use, and 200 at
most. `jumper.async.plain.queue` is 1000. "A processor that the program may use" is the count that `jumper.async.loops` uses already.

| CPUs that the program may use | Threads | Their memory when all have run, share and peak |
|---|---|---|
| 1 | 20 | 1.4 MB and 2.2 MB |
| 2 | 40 | 2.9 MB and 4.5 MB |
| 4 | 80 | 5.8 MB and 9.0 MB |
| 10 and more | 200 | 14.4 MB and 22.4 MB |

**What speaks against the recommendation,** from the same log (TS, "Above the rate of the test": three rounds at each rate, and the first
round of each cost more than the others):

- **Above the rate of the test the variant answers later.** At 1,500 a second its 99th percentile was 480, 59 and 21 ms, against 83, 227 and
  24 ms for the default. At 2,000 a second it was 1,093, 164 and 37 ms, against 296, 59 and 43 ms.
- **At 3,000 a second a request waits where the default refuses.** The median of the variant was 330 to 808 ms, against 7 to 102 ms. Its 99th
  percentile was 1,907, 581 and 553 ms, against 778, 212 and 204 ms. It refused 24.3, 13.0 and 18.0 percent, against 68.0, 16.2 and 19.3.
- **At 3,000 a second the variant is no smaller than the default.** Its peak was 31.9, 36.5 and 46.0 MiB, against 43.9, 38.2 and 36.9 MiB. The
  waiting requests take the memory that the threads gave back.
- **Handlers of one second, 25 requests a second, one CPU. A calculation, and no run.** 20 threads serve 20 requests a second. Five more come
  each second, and they wait. After about two minutes the queue holds about 600 requests, and the oldest is 30 seconds old, which is
  `server.request-timeout`. From then on every request waits about 30 seconds, and most end with 503. With 200 threads the same load keeps 25
  threads at work, and every answer comes after one second. One line of settings repairs it, and somebody must know to write it.

So the variant trades refusals for waiting. Up to the rate that the pool can serve, it is smaller and refuses less. Above that rate its callers
wait longer, and its gain in memory is gone. A service whose handlers block for long needs the old number.

## 3. What the owner should know before he says yes

- **A slow handler.** The pool runs 20 requests at a time on one CPU. When 20 handlers block, each for a second, the pool serves 20 requests a
  second, and the others wait in the queue. Spring would serve 200. This is the case that D-30 names: "Use `co_await` only for an endpoint that
  holds many connections open or waits on slow services". With 20 threads that advice is needed sooner than with 200. The other way out is one
  line of settings.
- **The database pool of 10.** Of 20 threads, 10 can be in a statement and 10 wait for a connection. With 200 threads, 190 waited. So the new
  default fits the pool better. The pool of 10 does not follow the CPUs. On 4 CPUs, 80 threads share 10 connections. That is Spring's ratio
  or better, and this record does not change it.
- **A request in the queue, and a limit in time.** It has one today. `server.request-timeout`, 30 seconds, counts from the last byte of the
  request (`http.hpp`, L5), so it counts the wait in the queue. A request whose time ends in the queue never starts, and a client that hangs up
  leaves the queue (`async.hpp`, at `jumper::blocking`). What the longer queue changes: when every handler is stuck, the first 1,000 requests
  wait up to 30 seconds for their 503. With a queue of 100, the 101st got its 503 at once.
  - *A limit of its own,* such as `jumper.async.plain.queue-timeout`, would give the 503 sooner. It is a new setting and new behaviour, and no
    run shows how long a request waits in the queue. **Not proposed now.** The second measurement should record the longest wait.
- **A request in the queue holds its body.** The body counts for `server.max-total-request-body-size` (D-87) while it waits. 8MB over 1,000 places
  is about 8 kB each. So with larger bodies that limit is full before the queue is, and the 503 comes from there.
- **Health checks, and a question.** A health check runs on a thread of the plain pool, and does not wait in the queue (`ops.hpp`). The pool
  starts such a run only when a thread is free and nothing waits (`libs/async/src/pool.cpp`). So a steady backlog, also a short one, keeps every
  check from running. After `jumper.health.max-age`, 30 seconds, such a check answers `DOWN` with `no_thread`, and `/actuator/health` with it.
  `ops.hpp` says of this rule: "So a peak of load takes no pod out of traffic". The longer queue weakens that sentence. One peak of 1,000
  requests of 1 s on 20 threads is a backlog of about 30 seconds: about 600 run, and the others end with 503 at `server.request-timeout`. That is
  as long as `max-age`. Today's 200 threads and 100 places take 300 of them, work those off in 2 seconds, and refuse 700. A calculation, and no
  run. A platform that asks a group with such a check takes the pod out of traffic, or starts it again. **This record changes nothing in
  `ops.hpp`.** The question for the owner: is that wanted for 0.1, or does a health check get a way past the queue? Nobody measured how long a
  backlog lasts.
- **The memory no longer has one number.** A service on 10 CPUs has the 200 threads of today, and their memory. The measurement of STOP-1 runs on
  one CPU, so it sees 20.

## 4. The exact words

One place in one header. Nothing else in `async.hpp` changes for this record.

| # | Header | The words now | The exact words | The reason | The price |
|---|---|---|---|---|---|
| 1 | `async.hpp`, the settings at the top | "Settings of this module, each a proposal until the first measurements:" | "Settings of this module. Each is a proposal until it is measured, but those of the plain pool: D-85 has their measurement, which was made on one processor only." | The sentence was a promise to come back after the measurement. For the plain pool that is now | The other four numbers stay a proposal |
| 2 | The same place | "`jumper.async.plain.threads`, 200, and `jumper.async.plain.queue`, 100: the pool of `jumper::plain_handler`." | "`jumper.async.plain.threads`, 0, and `jumper.async.plain.queue`, 1000: the pool of `jumper::plain_handler`. 0 means 20 threads for each processor that the program may use, and 200 at most. The 200 cap only that count: a number that is set, from 1 to 10000, is taken as it is. A request that finds every thread at work waits in the queue, inside the time limit of its request." | Section 1 | Sections 2 and 3 |

The 200 cap only the count that 0 gives. A number that is set is taken as it is, within the rule that the slice has today: from 1 to 10000.

## 5. Not built yet

Nothing of this record is left. **Built (#30):** 0 is the default, and the pool then has 20 threads for each processor that the program may use,
200 at most. The queue is 1000. The count reads the processors of the computer and the CPU limit of the container (`cpu.max`), and a part of a
processor counts as a whole one. `libs/async/tests/async_test.cpp` tests the calculation without a container.

## 6. The rest

- **The cost if we are wrong.** A service with blocking handlers on a small machine is slower than under Spring until somebody sets one line.
  The code of a full pool is JUMPER-ASYNC-0006, and the answer is 503.
- **What would reopen it.** A measurement on 2 or 4 CPUs that does not follow the calculation. A second measurement in which the variant is
  over STOP-1. A real service that needs the 200.
- **Rows for the map.** Section 7 of `01-spring-map.md`: the two settings of Tomcat.
- **D-53.** Its table of settings says 200 and 100 for the plain pool. This record replaces those two lines, and nothing else of D-53.
- **Where it shows.** `libs/async/include/jumper/async/async.hpp`.
