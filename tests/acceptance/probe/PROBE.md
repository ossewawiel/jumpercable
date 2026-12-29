# The probe program

A small program that exists only to be judged. `reference/` holds it in Spring. A Jumpercable version must do the same, and
`tests/acceptance/lifecycle.py` compares the two. `scenarios.json` lists what the judge does, and `answers.json` what Spring did.

## What it does

**Settings.** One prefix, `probe`. The document that describes the settings gives each one this type, default and description, word for word.

| Key | Type | Default | Description |
|---|---|---|---|
| `probe.max-lines` | integer | `10` | Most lines in one order. |
| `probe.order.a` | text | `code` | Set in the code only. |
| `probe.order.b` | text | `code` | Set up to the packaged file. |
| `probe.order.c` | text | `code` | Set up to the file outside. |
| `probe.order.d` | text | `code` | Set up to the profile file. |
| `probe.order.e` | text | `code` | Set up to the environment. |
| `probe.order.f` | text | `code` | Set up to the command line. |
| `probe.tags` | list of text | none | Any words. |
| `probe.waits` | list of duration | none | Times in every accepted form. |
| `probe.sizes` | list of size | none | Sizes in every accepted form. |
| `probe.startup-task` | duration | `0s` | How long the startup task runs. |
| `probe.own-greeter` | true or false | `false` | Registers the program's own greeter. |
| `probe.fault` | text | none | Makes the start fail: cycle, constructor or startup-task. |
| `probe.ledger.enabled` | true or false | `false` | Turns the ledger starter on. |

A list in one text is split at the commas. A duration takes `ns`, `us`, `ms`, `s`, `m`, `h` or `d`, a minus sign, or the ISO form such as `PT1M30S`. A
bare number is milliseconds. A size takes `B`, `KB`, `MB`, `GB` or `TB` in capitals, in steps of 1024, and a bare number is bytes. A value that
cannot be read stops the start, and the report names the key and the value.

**Packaged files.** `application.yaml` sets `probe.order.b` to `f` to `packaged`. `application-packed.yaml`, for the profile `packed`, sets `b`
and `c` to `packaged profile`.

**Components.** `reporter` needs `cache`, and `cache` needs `store`. The program registers them in the order `cache`, `reporter`, `store`, so the
order of registration differs from the order of construction. With `probe.fault=constructor` the constructor of `reporter` throws "the reporter
cannot be built". With `probe.fault=cycle` three more components exist, `alpha`, `beta` and `gamma`. Each needs the next, and `gamma` needs `alpha`.

**Starters.** `greeting` supplies a default greeter that says "the starter's greeting". With `probe.own-greeter=true` the program registers its
own component, named `ownGreeter`, that says "the program's greeting". `ledger` is off until `probe.ledger.enabled=true`.
The condition report shows a starter as inactive when its default is replaced. The reason then names `ownGreeter`, and the reason for `ledger`
names `probe.ledger.enabled`.

**Startup task.** It runs for `probe.startup-task`. With `probe.fault=startup-task` it throws "the startup task failed".

**Failed start.** The report goes to standard output or standard error. The program destroys what it built and ends with a code other than 0.

**Stop.** The stop request is SIGTERM on Linux and Ctrl+Break on Windows. Readiness turns false, new requests are refused, the running request
gets its answer, the components are destroyed, and the program ends with 0.

**Journal.** Lines on standard output that start with `PROBE `. Each line is flushed at once, because the judge reads them while the program runs.

| Line | When |
|---|---|
| `built <name>`, `destroyed <name>` | `store`, `cache` or `reporter` is built or destroyed. No other component writes this |
| `startup task finished` | The startup task ends well |
| `ready` | Readiness turns true |
| `not ready` | Readiness turns false after `ready`. After a failed start the line is optional |
| `request started`, `request finished` | At the two ends of `/slow` |

**Routes.**

| Request | Answer |
|---|---|
| `GET /settings` | The bound settings as JSON: `maxLines`, `order`, `tags`, `waitsInMilliseconds`, `sizesInBytes`. `order` is an object with the keys `a` to `f`. Whole numbers, rounded towards zero. A list that is not set is `[]` |
| `GET /greeting` | The greeter's text |
| `GET /slow` | `done`, after 1.5 seconds |
| `POST /orders` | `accepted`, for `{"name", "count"}` with a name that is not blank and a count from 1 to 5 |
| `GET` on each pattern below | The pattern itself, as text |
| `GET /actuator/health/readiness` | 200 when ready. Before that 503, or the port is still closed |

Patterns: `/items/{id}`, `/items/special`, `/items/x*`, `/items/**`, `/{kind}/special`, `/items/{id}/parts/{part}`, `/items/{id}/parts/first`,
`/{kind}/longest`, `/files/x*`, `/files/**`.

**Arguments** have the form `--key=value`. The program reads `application.yaml` and `application-<profile>.yaml` from its working folder and
from `config/` in it, and `config/` wins. With no active profile it reads `application-default.yaml`. A file may write `maxLines` for `max-lines`.
In the environment `PROBE_MAXLINES` sets `probe.max-lines`, and `PROBE_TAGS_0` sets the first tag.

## What a Jumpercable version still needs from step 4

- Its own row under `names` in `scenarios.json`: the settings that choose the profiles and the port.
- A reader for its settings document and one for its condition report, in `METADATA` and `CONDITIONS` of `lifecycle.py`.

## Planted faults

The variable `PLANT` names one entry of `planted` in `scenarios.json`, and the reference then breaks it. A Jumpercable version does not need this.
