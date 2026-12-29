# The acceptance tests

`bench/README.md` is the contract. For the public routes the right answers come from the public application, recorded in `answers.json`.
Whoever writes a service does not write these tests (BD-02).

| File | Does |
|---|---|
| `acceptance.py` | Tests one service at a base address. Exit 0 or 1, one line per check, a diff under each failure. About 9 seconds |
| `answers.json` | What the public application answered: request, status, media type, body. `{new}` stands for a new random name |
| `keys.py` | Makes the RSA pair, the good token and the bad ones. Make keys per run and never commit them |
| `faults.py` | Breaks one promise at a time and demands that `acceptance.py` fails on the check for it |
| `fake.py` | A small in-memory service that keeps the contract. It proves the checks for **our** parts. It is no rival |

## Run

In the image `jumper-bench/tools`, on the network of the service, with this folder at `/tests`:

```
python /tests/keys.py /run/keys
python /tests/acceptance.py http://service:8080 --traces /run/bench/traces.jsonl --service-name NAME \
    --private-key /run/keys/private.pem --issuer X --audience Y
python /tests/acceptance.py ... --database-down     # while the database is paused; then unpause and run the first again
python /tests/faults.py http://service:8080 ...     # the same arguments, also with --database-down
python /tests/faults.py --fake
```

- The public application needs `--public-only --live /actuator/health/liveness --ready /actuator/health/readiness`.
- Without `--traces` no trace is checked, and the run says so.
- `python acceptance.py http://original:8080 --record` writes `answers.json` again. It refuses data that is not fresh.
- A run never changes a seed fruit. It adds six new fruits, or seven with our route, and the prices that it sets are on its own new fruit and are
  gone at the end. Run the faults on data that you throw away: they add hundreds of fruits.

## What is ignored, and why

| Ignored | Why |
|---|---|
| The `id` of a new fruit | A sequence gives it. It must be a whole number above 10, no two may be equal, and a read must give the same one |
| The order of fruits and of prices | The contract fixes none |
| Fruits that are not in the seed data | Earlier runs added them. The run does look for its own new fruits |
| The body and media type of an error | The contract fixes none. The 404 of `GET /fruits/{name}` must have no body |
| Which error status a taken name gets | The contract says "an error status". The public application says 500. Apple must stay as it was |
| Other headers, and the body of the health routes | The contract names none |
| Names and attributes of spans, except the operation and `service.name` | The contract names none. The public application writes `FruitService#x`, so that counts too |

Numbers compare as decimals: 1.10 equals 1.1, and `"1.29"` or 1.2899999 does not equal 1.29.

## Traces

- A sampled request must give a span with the operation's name. Its parents must lead through a server span to the id that the
  request sent, and so must those of every other span in the trace. Beside them there must be a span for SQL, and four for `PUT`: lock, delete,
  insert, read.
- A server span has the kind SERVER, or the attribute `span_kind` = `server`: the exporter of one framework sends no kind.
- A span without an id is skipped. A service may continue an all-zero trace id, and the contract only says that a malformed header gives no error.
- 100 requests with the flag 00 must leave no span.
- Of 1,000 requests without a header, 65 to 139 must be sampled. The number of sampled requests follows the binomial distribution with n = 1,000
  and p = 0.1. `bounds()` adds up its exact tails and cuts at most 0.00005 on each side, so a correct service fails less than once in 10,000 runs.
  Only traces count whose operation started while nothing but these requests ran.
- The run waits 6.5 s before it says that a span did not come: the public application batches for 5 s and the collector needs one more. It waits
  at most 15 s for a span that must come. A service that batches for longer than 5 s can hide a wrong span.

## The faults and what each run gave

Runs of 2026-12-27. Every run begins without a fault, and that must pass.

| Run | No fault | Faults caught |
|---|---|---|
| Public application, `--public-only` | 42 checks passed | 45 of 45 |
| Public application, database paused | 1 check passed, `down-ready` skipped | 2 of 2 |
| `fake.py`, everything | 71 checks passed | 85 of 85 |
| `fake.py`, database down | 2 checks passed | 4 of 4 |
| Axum, and userver, everything | 71 checks passed each | 85 of 85 each |
| Axum, and userver, database paused | 2 checks passed each | 4 of 4 each |

Two faults went into the source of the rivals as well. Axum without its transaction failed `prices-unknown-store`, `prices-store-twice` and
`prices-concurrent`. userver without its check of the issuer did not get as far as these tests: `measure.py` saw that it starts without `TOKEN_ISSUER`.

- **List (9):** a lost field, a price as text, a price a little off, a lost fruit, a lost price, a fruit twice, a wrong media type, fruits
  without prices left out, empty prices shown.
- **One fruit (5):** another fruit's id, one price only, a 404 with a body, 200 with `null` for an unknown name, a name that ignores case.
- **New fruit (15):** `null` or empty text shown, no `id`, the `id` of the request taken, the description lost, six wrong answers to bad
  input, any media type accepted, 200 for a taken name, a taken name saved, 404 for an unknown method.
- **Health (6):** live lost, ready never. With the database down: live fails, live slow, ready always, ready slow.
- **Prices (21):** a refused list half saved (negative or missing price, unknown store, store twice), a refused list that empties, wrong
  status or silent repair for each kind of bad list, prices not saved, old prices kept, the empty list refused, ignored or shown, two
  writers at once refused or mixed, other fruits hit.
- **Tokens (18):** each of the thirteen bad kinds accepted alone, among them a token that expired five seconds ago, any token accepted, a
  refused token that still saves, 403 for 401, a good token refused, the body judged before the token.
- **Traces (15):** header ignored, another parent, flag 01 dropped, flag 00 forced, everything, nothing or twice as much sampled, an error
  for a malformed header, no span for the operation, for the server or for SQL, no span of the kind server, a loose operation, one span for
  the whole transaction, a wrong service name.
