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

**Events.** The program has one event class of its own, with no base class. Three components, `red`, `green` and `blue`, each listen to exactly that
class. Another component publishes it, on the thread that runs the route. The event carries three things: whether a listener must refuse, which
thread publishes, and a count of calls that the listeners of this one publish share. It may hold a pointer to the count.

A listener does this, in this order:

1. It waits 50 milliseconds on its own thread.
2. It adds one to the count.
3. It writes its line to the journal. It compares its own thread with the one in the event.
4. If a listener must refuse, and the count is now 2, it throws an exception of a class that the program defines for this alone.

So the second listener to run throws, whichever that is. The publisher writes `publish returned` directly after the publish call returns. When
the call throws, it catches the exception. It writes `publish failed with the listener's exception` when it can catch it as that class, and
`publish failed with another exception` when it cannot. Both routes below answer after that line.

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
| `listener <name> ran on the publisher's thread`, `listener <name> ran on another thread` | A listener ran. The name is `red`, `green` or `blue` |
| `publish returned`, `publish failed with the listener's exception`, `publish failed with another exception` | The publish call ended, well or with an exception |

**Routes.**

| Request | Answer |
|---|---|
| `GET /settings` | The bound settings as JSON: `maxLines`, `order`, `tags`, `waitsInMilliseconds`, `sizesInBytes`. `order` is an object with the keys `a` to `f`. Whole numbers, rounded towards zero. A list that is not set is `[]` |
| `GET /greeting` | The greeter's text |
| `GET /slow` | `done`, after 1.5 seconds |
| `POST /events/heard` | `done`, after publishing an event that no listener refuses. The request has no body |
| `POST /events/refused` | `done`, after publishing an event that the second listener refuses. The request has no body |
| `POST /orders` | `accepted`, for `{"name", "count"}` with a name that is not blank and a count from 1 to 5 |
| `GET` on each pattern below | The pattern itself, as text |
| `GET /actuator/health/readiness` | 200 when ready. Before that 503, or the port is still closed |

Patterns: `/items/{id}`, `/items/special`, `/items/x*`, `/items/**`, `/{kind}/special`, `/items/{id}/parts/{part}`, `/items/{id}/parts/first`,
`/{kind}/longest`, `/files/x*`, `/files/**`.

**Arguments** have the form `--key=value`. The program reads `application.yaml` and `application-<profile>.yaml` from its working folder and
from `config/` in it, and `config/` wins. With no active profile it reads `application-default.yaml`. A file may write `maxLines` for `max-lines`.
In the environment `PROBE_MAXLINES` sets `probe.max-lines`, and `PROBE_TAGS_0` sets the first tag.

## What the judge of events leaves free

The judge counts calls and different names, and does not look at which listener came first. Two differences from Spring stay out of it:

- **The order of listeners** (D-40, D-44). Any of the three may run second.
- **Events of derived classes** (D-44). The event has no base class, and no listener listens to one.

It also does not test whether a listener of another class stays silent, when a component begins and ends to hear, what a listener of `ready` or `not ready` that throws does, a second publish
after one that failed, or publishing from two threads at once. The text of APP-07 names none of these.

In Jumpercable, `.listens<E>(&T::function)` adds a listener and `jumper::Events::publish` publishes.

## What a Jumpercable version still needs from step 4

- Its own row under `names` in `scenarios.json`: the settings that choose the profiles and the port.
- A reader for its settings document and one for its condition report, in `METADATA` and `CONDITIONS` of `lifecycle.py`.

## Planted faults

The variable `PLANT` names one entry of `planted` in `scenarios.json`, and the reference then breaks it. A Jumpercable version does not need this.
