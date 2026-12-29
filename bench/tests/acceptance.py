"""Acceptance tests for the reference service.

bench/README.md is the contract. answers.json holds what the public application answered; `--record` asks it again.
Exit 0 when every check passes, else 1. One line per check, and a diff under each failure.
"""
import argparse
import http.client
import json
import math
import re
import secrets
import sys
import threading
import time
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor
from decimal import Decimal
from pathlib import Path
from urllib.parse import quote, urlsplit

import keys

ANSWERS = Path(__file__).with_name("answers.json")
JSON = "application/json"
SEEDS = ("Apple", "Pear", "Banana", "Orange", "Strawberry", "Mango", "Grape", "Pineapple", "Watermelon", "Kiwi")

# Every request to the public application: name, method, path, body, media type. {new} stands for a new random name.
REQUESTS = [
    ("list", "GET", "/fruits", None, None),
    *((f"fruit-{name}", "GET", f"/fruits/{name}", None, None) for name in SEEDS),
    ("unknown-name", "GET", "/fruits/{new}", None, None),
    ("name-in-lower-case", "GET", "/fruits/apple", None, None),
    ("post-with-description", "POST", "/fruits", '{"name":"{new}","description":"Smooth, \\"sweet\\" and 甘い"}', JSON),
    ("post-without-description", "POST", "/fruits", '{"name":"{new}"}', JSON),
    ("post-empty-description", "POST", "/fruits", '{"name":"{new}","description":""}', JSON),
    ("post-own-id", "POST", "/fruits", '{"id":1,"name":"{new}"}', JSON),
    ("post-with-charset", "POST", "/fruits", '{"name":"{new}"}', JSON + "; charset=utf-8"),
    ("broken-json", "POST", "/fruits", '{"name":"{new}"', JSON),
    ("no-body", "POST", "/fruits", "", JSON),
    ("missing-name", "POST", "/fruits", '{"description":"Nameless"}', JSON),
    ("null-name", "POST", "/fruits", '{"name":null}', JSON),
    ("empty-name", "POST", "/fruits", '{"name":""}', JSON),
    ("blank-name", "POST", "/fruits", '{"name":"   "}', JSON),
    ("wrong-media-type", "POST", "/fruits", '{"name":"{new}"}', "text/plain"),
    ("no-media-type", "POST", "/fruits", '{"name":"{new}"}', None),
    ("taken-name", "POST", "/fruits", '{"name":"Apple","description":"Taken"}', JSON),
    ("delete-fruits", "DELETE", "/fruits", None, None),
    ("delete-fruit", "DELETE", "/fruits/Apple", None, None),
]

OLD = {1: "1.29", 2: "2.50", 4: "189.99"}
NEW = {2: "0", 3: "0.10", 5: "7", 8: "9999999999.99"}  # Zero is not negative. The last one needs a double or better.

OPERATIONS = ("getAllFruits", "getFruitByName", "createFruit", "replacePrices")
UNSAMPLED, UNMARKED, PART, MISS = 100, 1000, 0.1, 1e-4
SETTLE = 6.5   # The public application batches for 5 s, and the collector writes a second later.
PATIENCE = 15
MALFORMED = ("garbage", "", "00", "00-abc-def-01", f"00-{'0' * 32}-{'1' * 16}-01", f"00-{'1' * 32}-{'0' * 16}-01",
             f"00-{'x' * 32}-{'1' * 16}-01", f"ff-{'1' * 32}-{'1' * 16}-01", f"00-{'1' * 32}-{'1' * 16}", "00-" + "1" * 500)


class Failed(Exception):
    pass


def need(condition, text):
    if not condition:
        raise Failed(text)


def no_twins(pairs):
    need(len(dict(pairs)) == len(pairs), f"a field appears twice: {[name for name, _ in pairs]}")
    return dict(pairs)


def parse(text):
    """Numbers become decimals, so 1.10 equals 1.1 and 1.2899999 does not equal 1.29."""
    return json.loads(text, parse_float=Decimal, parse_int=Decimal, object_pairs_hook=no_twins)


def show(value):
    return "nothing" if value is None else json.dumps(value, ensure_ascii=False, default=str)[:300]


def differences(want, got, path=""):
    if isinstance(want, dict) and isinstance(got, dict):
        for name in want | got:
            if name not in got:
                yield f"{path}.{name}: want {show(want[name])}, the field is missing"
            elif name not in want:
                yield f"{path}.{name}: want no such field, got {json.dumps(got[name], default=str)[:300]}"
            else:
                yield from differences(want[name], got[name], f"{path}.{name}")
    elif isinstance(want, list) and isinstance(got, list):
        if len(want) != len(got):
            yield f"{path}: want {len(want)} entries, got {len(got)}"
        for i, (w, g) in enumerate(zip(want, got)):
            yield from differences(w, g, f"{path}[{i}]")
    elif type(want) is not type(got) or want != got:
        yield f"{path or 'body'}: want {type(want).__name__} {show(want)}, got {type(got).__name__} {show(got)}"


def in_order(fruit):
    """The contract fixes no order for prices, so sort them by store."""
    if isinstance(fruit, dict) and isinstance(fruit.get("storePrices"), list):
        try:
            return fruit | {"storePrices": sorted(fruit["storePrices"], key=lambda price: price["store"]["id"])}
        except (KeyError, TypeError):
            pass
    return fruit


def same(want, got):
    found = list(differences(in_order(want), in_order(got)))
    need(not found, "\n".join(found[:12] + ([f"and {len(found) - 12} more"] if len(found) > 12 else [])))


class Answer:
    def __init__(self, response, seconds):
        self.status, self.raw, self.seconds = response.status, response.read(), seconds
        self.type = (response.getheader("Content-Type") or "").split(";")[0].strip().lower()

    def body(self):
        need(self.type == JSON, f"want media type {JSON}, got {self.type or 'none'}")
        try:
            return parse(self.raw)
        except ValueError as error:
            raise Failed(f"the body is not JSON: {error}: {self.raw[:200]}") from None

    def expect(self, status):
        need(self.status == status, f"want status {status}, got {self.status}: {self.raw[:200].decode(errors='replace')}")
        return self


class Service:
    def __init__(self, base):
        self.host = urlsplit(base).netloc

    def connect(self, timeout=10):
        return http.client.HTTPConnection(self.host, timeout=timeout)

    def call(self, method, path, body=None, media=None, connection=None, timeout=10, **headers):
        """Header names use _ for -. A None leaves the header out."""
        headers = {name.replace("_", "-"): value for name, value in headers.items() if value is not None}
        if media:
            headers["Content-Type"] = media
        own = connection or self.connect(timeout)
        start = time.monotonic()
        try:
            own.request(method, path, None if body is None else body.encode(), headers)
            response = own.getresponse()
            answer = Answer(response, 0)
            answer.seconds = time.monotonic() - start
            return answer
        finally:
            if not connection:
                own.close()


def new_name():
    return f'Kaki é水 & "q" {secrets.token_hex(6)}'


def fill(value, name):
    if isinstance(value, dict):
        return {key: fill(entry, name) for key, entry in value.items()}
    return name if value == "{new}" else value


def ask(service, method, path, body, media, name):
    body = body and body.replace("{new}", json.dumps(name)[1:-1])
    return service.call(method, path.replace("{new}", quote(name, safe="")), body, media)


def record(service):
    fruits = json.loads(service.call("GET", "/fruits").raw)
    if len(fruits) != len(SEEDS):
        sys.exit(f"record on fresh data: /fruits holds {len(fruits)} fruits and not {len(SEEDS)}")
    lines = []
    for title, method, path, body, media in REQUESTS:
        name = new_name()
        answer = ask(service, method, path, body, media, name)
        text = answer.raw.decode()
        content = json.loads(text) if text and answer.type == JSON else text
        if isinstance(content, dict) and content.get("name") == name:
            content["name"] = "{new}"
        lines.append(json.dumps({"check": title, "method": method, "path": path, "body": body, "media": media, "answer": {
            "status": answer.status, "type": answer.type, "body": content}}, ensure_ascii=False))
    ANSWERS.write_text("[\n" + ",\n".join(lines) + "\n]\n", encoding="utf-8")
    print(f"recorded {len(lines)} answers")


def bounds(n, p, miss):
    """The narrowest range that a correct service leaves with a chance of at most miss/2 on each side (binomial)."""
    chance = [math.comb(n, k) * p**k * (1 - p) ** (n - k) for k in range(n + 1)]
    low, high, below, above = 0, n, chance[0], chance[n]
    while below <= miss / 2:
        low += 1
        below += chance[low]
    while above <= miss / 2:
        high -= 1
        above += chance[high]
    return low, high


class Tests:
    def __init__(self, options):
        self.options, self.service = options, Service(options.base)
        self.answers = {answer["check"]: answer for answer in parse(ANSWERS.read_text(encoding="utf-8"))}
        self.seeds = {fruit["name"]: fruit for fruit in self.answers["list"]["answer"]["body"]}
        self.stores = {price["store"]["id"]: price["store"] for fruit in self.seeds.values() for price in fruit["storePrices"]}
        self.made = []
        self.failed = self.passed = 0
        self.issuer = None
        if options.private_key:
            self.issuer = keys.Issuer(keys.load(options.private_key), options.issuer, options.audience)

    def check(self, name, test, *arguments):
        try:
            text = test(*arguments)
            self.passed += 1
            print(f"ok   {name}" + (f": {text}" if text else ""), flush=True)
        except (Failed, OSError, http.client.HTTPException) as error:
            self.failed += 1
            text = str(error) if isinstance(error, Failed) else repr(error)
            print(f"FAIL {name}: " + text.replace("\n", "\n     "), flush=True)

    # The public routes.

    def replay(self, recorded):
        name, want = new_name(), recorded["answer"]
        answer = ask(self.service, recorded["method"], recorded["path"], recorded["body"], recorded["media"], name)
        if recorded["check"] == "taken-name":  # The contract asks for "an error status". The public application says 500.
            need(400 <= answer.status <= 599, f"want an error status, got {answer.status}")
            return self.reads_as(self.seeds["Apple"], "Apple")
        answer.expect(want["status"])
        if want["status"] == 200 and recorded["method"] == "GET":
            self.fits_list(answer.body()) if recorded["check"] == "list" else same(want["body"], answer.body())
        elif want["status"] == 200:
            got = answer.body()
            need(isinstance(got, dict), f"want an object, got {show(got)}")
            number = got.get("id")  # The sequence gives the id, so only its kind is fixed.
            need(isinstance(number, Decimal) and number > len(SEEDS) and number % 1 == 0, f"want a new id, got {show(number)}")
            same(fill(want["body"], name) | {"id": number}, got)
            self.made.append(got)
        elif want["body"] == "":
            need(answer.raw == b"", f"want no body, got {answer.raw[:200]}")
        elif "{new}" in (recorded["body"] or ""):
            self.service.call("GET", "/fruits/" + quote(name, safe="")).expect(404)

    def fits_list(self, got):
        """Fruits that a run added are ignored here, and so is the order."""
        need(isinstance(got, list) and all(isinstance(fruit, dict) for fruit in got), "want a list of objects")
        ours = [fruit for fruit in got if fruit.get("name") in self.seeds]
        ours.sort(key=lambda fruit: str(fruit["name"]))
        want = sorted(self.seeds.values(), key=lambda fruit: fruit["name"])
        names = [fruit["name"] for fruit in ours]
        need(names == [fruit["name"] for fruit in want], f"want each seed fruit once, got {names}")
        for expected, fruit in zip(want, ours):
            same(expected, fruit)

    def reads_as(self, want, name):
        same(want, self.service.call("GET", "/fruits/" + quote(name, safe="")).expect(200).body())

    def new_fruits_read(self):
        need(self.made, "no POST gave a fruit")
        need(len({fruit["id"] for fruit in self.made}) == len(self.made), "two new fruits have the same id")
        for fruit in self.made:
            self.reads_as(fruit, fruit["name"])

    def in_list(self, *fruits):
        need(fruits, "no POST gave a fruit")
        listed = defaultdict(list)
        for fruit in self.service.call("GET", "/fruits").expect(200).body():
            listed[fruit.get("name")].append(fruit)
        for fruit in fruits:
            need(len(listed[fruit["name"]]) == 1, f"want {show(fruit['name'])} once in the list, got {len(listed[fruit['name']])}")
            same(fruit, listed[fruit["name"]][0])

    def health(self, path, status, seconds=5):
        answer = self.service.call("GET", path, timeout=seconds + 3).expect(status)
        need(answer.seconds <= seconds, f"want an answer within {seconds} s, got it after {answer.seconds:.1f} s")
        return f"{answer.seconds:.2f} s"

    # Our route: replace the prices.

    def make_priced(self):
        name = new_name()
        self.priced = self.service.call("POST", "/fruits", json.dumps({"name": name}), JSON).expect(200).body()
        self.path = f"/fruits/{quote(name, safe='')}/prices"

    def put(self, prices, path=None, media=JSON, good=True, **headers):
        body = prices if isinstance(prices, str) else as_body(prices.items())
        if good:
            headers["Authorization"] = self.issuer.good()
        return self.service.call("PUT", path or self.path, body, media, **headers)

    def with_prices(self, prices):
        listed = [{"store": self.stores[store], "price": Decimal(price)} for store, price in prices.items()]
        return self.priced | ({"storePrices": listed} if listed else {})

    def holds(self, prices):
        self.reads_as(self.with_prices(prices), self.priced["name"])

    def replaces(self, *lists):
        for prices in lists:
            same(self.with_prices(prices), self.put(prices).expect(200).body())
            self.holds(prices)
            self.in_list(self.with_prices(prices))

    def refuses(self, status, *bodies, **arguments):
        for body in bodies:
            self.put(OLD).expect(200)
            self.put(body, **arguments).expect(status)
            self.holds(OLD)

    def method_unknown(self, method):
        self.service.call(method, self.path, Authorization=self.issuer.good()).expect(405)

    def concurrent(self, writers=6, rounds=5):
        """The lists overlap and name their stores in different orders, so a missing lock gives a deadlock, a refusal or a mix."""
        with ThreadPoolExecutor(writers) as pool:
            for turn in range(rounds):
                lists = [{(first + step) % 8 + 1: f"{first + 1}{turn}.{step}5" for step in range(5)} for first in range(writers)]
                gate = threading.Barrier(writers)
                answers = list(pool.map(lambda prices: (gate.wait(), self.put(prices))[1], lists))
                for prices, answer in zip(lists, answers):
                    same(self.with_prices(prices), answer.expect(200).body())
                final = in_order(self.service.call("GET", self.path.removesuffix("/prices")).expect(200).body())
                need(any(not list(differences(in_order(self.with_prices(prices)), final)) for prices in lists),
                     f"the prices equal none of the {writers} lists: "
                     + show({str(price["store"]["id"]): price["price"] for price in final.get("storePrices", [])}))

    def prices(self):
        good = as_body(OLD.items())
        self.check("prices-replace", self.replaces, OLD, NEW)
        self.check("prices-empty", self.replaces, OLD, {})
        self.check("prices-unknown-fruit", lambda: self.put(OLD, f"/fruits/{secrets.token_hex(8)}/prices").expect(404) and None)
        self.check("prices-missing-price", self.refuses, 400, '[{"storeId":3,"price":1.5},{"storeId":5}]',
                   '[{"storeId":3,"price":1.5},{"storeId":5,"price":null}]')
        self.check("prices-negative-price", self.refuses, 400, as_body([(3, "1.5"), (5, "-0.01")]))
        self.check("prices-unknown-store", self.refuses, 409, as_body([(3, "1.5"), (5, "2.5"), (999, "3.5")]))
        self.check("prices-store-twice", self.refuses, 409, as_body([(3, "1.5"), (5, "2.5"), (3, "3.5")]))
        self.check("prices-broken-json", self.refuses, 400, good[:-1], "")
        self.check("prices-wrong-media-type", lambda: self.refuses(415, as_body(NEW.items()), media="text/plain"))
        self.check("prices-unknown-method", lambda: [self.method_unknown(method) for method in ("GET", "DELETE")] and None)
        self.check("prices-concurrent", self.concurrent)
        self.check("token-good", lambda: self.put(OLD).expect(200) and None)
        for kind, header in self.issuer.bad().items():
            self.check(f"token-{kind}", lambda: self.refuses(401, as_body(NEW.items()), good=False, Authorization=header))
        self.check("token-before-body", lambda: self.refuses(401, good[:-1], as_body([(999, "1")]), good=False))
        self.check("prices-emptied-at-the-end", self.replaces, {})

    # Traces.

    def send_traced(self):
        self.offset = Path(self.options.traces).stat().st_size if Path(self.options.traces).exists() else 0
        self.unsampled, self.sampled = set(), {}
        nowhere = f"/fruits/{secrets.token_hex(8)}"
        connection = self.service.connect()
        for _ in range(UNSAMPLED):
            trace = secrets.token_hex(16)
            self.unsampled.add(trace)
            self.service.call("GET", nowhere, connection=connection, traceparent=f"00-{trace}-{secrets.token_hex(8)}-00").expect(404)
        connection.close()

        def many(count):
            line = self.service.connect()
            for _ in range(count):
                self.service.call("GET", nowhere, connection=line).expect(404)
            line.close()
        self.window = [time.time_ns()]
        with ThreadPoolExecutor(8) as pool:
            list(pool.map(many, [UNMARKED // 8] * 8))
        self.window.append(time.time_ns())

        requests = {"getAllFruits": ("GET", "/fruits"), "getFruitByName": ("GET", "/fruits/Kiwi"),
                    "createFruit": ("POST", "/fruits", json.dumps({"name": new_name()}), JSON)}
        if self.ours:
            requests["replacePrices"] = ("PUT", self.path, as_body(OLD.items()), JSON)
        for operation, request in requests.items():
            trace, parent = secrets.token_hex(16), secrets.token_hex(8)
            self.sampled[operation] = trace, parent
            self.service.call(*request, traceparent=f"00-{trace}-{parent}-01",
                              Authorization=self.issuer.good() if operation == "replacePrices" else None).expect(200)
        self.sent = time.monotonic()
        return f"{UNSAMPLED + UNMARKED + len(requests)} requests"

    def malformed(self):
        for header in MALFORMED:
            try:
                same(self.seeds["Kiwi"], self.service.call("GET", "/fruits/Kiwi", traceparent=header).expect(200).body())
            except (Failed, OSError, http.client.HTTPException) as error:
                raise Failed(f"traceparent {header[:60]!r}: {error}") from None

    def read_spans(self):
        self.spans = defaultdict(dict)
        if not Path(self.options.traces).exists():
            return
        with open(self.options.traces, "rb") as file:
            file.seek(self.offset)
            lines = file.read().split(b"\n")[:-1]
        for line in filter(None, lines):
            for resource in json.loads(line).get("resourceSpans", []):
                service = {a["key"]: a["value"].get("stringValue") for a in resource.get("resource", {}).get("attributes", [])}
                for scope in resource.get("scopeSpans", []):
                    for span in filter(has_ids, scope.get("spans", [])):
                        self.spans[span["traceId"]][span["spanId"]] = span | {"service": service.get("service.name")}

    def operation(self, name):
        """The span with the operation's name, inside a server span whose parent is the request's id, and SQL spans beside it."""
        trace, sent = self.sampled[name]
        spans = self.spans.get(trace, {})
        need(spans, f"no span of trace {trace}")
        named = [span for span in spans.values() if is_operation(span, name)]
        need(len(named) == 1, f"want one span FruitService.{name}, got the spans {sorted(span['name'] for span in spans.values())}")
        above = set()
        for span in [*named, *spans.values()]:
            chain = [span]
            while chain[-1].get("parentSpanId") != sent:
                parent = spans.get(chain[-1].get("parentSpanId"))
                need(parent and parent not in chain, f"the parents of {[s['name'] for s in chain]} do not lead to the request's id {sent}")
                chain.append(parent)
            if span is named[0] and not above:
                need(len(chain) > 1, "the operation has no server span above it")
                need(is_server(chain[-1]), f"the first span, {chain[-1]['name']}, is not a server span")
                above = {link["spanId"] for link in chain}
        statements = len(spans) - len(above)
        least = 4 if name == "replacePrices" else 1  # Lock, delete, insert and read.
        need(statements >= least, f"want {least} or more spans for SQL, got {statements}")

    def wait_for_spans(self):
        """Until each sampled trace is complete, and long enough for a span that must not come."""
        while True:
            self.read_spans()
            waited = time.monotonic() - self.sent
            try:
                for name in self.sampled:
                    self.operation(name)
                done = waited > SETTLE
            except Failed:
                done = waited > PATIENCE
            if done:
                return
            time.sleep(0.25)

    def service_name(self):
        names = {span["service"] for trace, _ in self.sampled.values() for span in self.spans.get(trace, {}).values()}
        need(names == {self.options.service_name}, f"want {self.options.service_name}, got {names}")

    def none_unsampled(self):
        found = self.unsampled & self.spans.keys()
        need(not found, f"{len(found)} of {UNSAMPLED} traces with the flag 00 were written")

    def ratio(self):
        """Counts operations that started while only requests without a header ran."""
        low, high = bounds(UNMARKED, PART, MISS)
        sent = self.unsampled | {trace for trace, _ in self.sampled.values()}
        count = sum(trace not in sent and any(
            is_operation(span, "getFruitByName") and self.window[0] <= int(span["startTimeUnixNano"]) <= self.window[1]
            for span in spans.values()) for trace, spans in self.spans.items())
        need(low <= count <= high, f"want {low} to {high} of {UNMARKED} requests sampled, got {count}")
        return f"{count} of {UNMARKED}, allowed {low} to {high}"

    # The runs.

    def run(self):
        options = self.options
        self.ours = not options.public_only
        self.check("live", self.health, options.live, 200)
        self.check("ready", self.health, options.ready, 200)
        if self.ours:
            self.check("priced-fruit", self.make_priced)
            if self.failed and not hasattr(self, "path"):
                return
        if options.traces:
            self.check("trace-requests", self.send_traced)
            self.check("trace-malformed", self.malformed)
        for recorded in self.answers.values():
            self.check(recorded["check"], self.replay, recorded)
        self.check("new-fruits-read", self.new_fruits_read)
        self.check("new-fruits-in-list", lambda: self.in_list(*self.made))
        if self.ours:
            self.prices()
        self.check("seed-unchanged", self.replay, self.answers["list"])
        if not options.traces:
            print("skip trace-*: no --traces")
        elif hasattr(self, "sent"):
            self.wait_for_spans()
            for name in self.sampled:
                self.check(f"trace-{name}", self.operation, name)
            if options.service_name:
                self.check("trace-service-name", self.service_name)
            self.check("trace-unsampled", self.none_unsampled)
            self.check("trace-ratio", self.ratio)

    def run_database_down(self):
        """Live must answer while ready waits, so both are asked at once."""
        with ThreadPoolExecutor(3) as pool:
            waiting = [pool.submit(self.health, self.options.ready, 503, 2) for _ in range(3)] if not self.options.public_only else []
            time.sleep(0.1)
            self.check("down-live", lambda: [self.health(self.options.live, 200, 1) for _ in range(3)][-1])
            if waiting:
                self.check("down-ready", lambda: [answer.result() for answer in waiting][-1])
            else:
                print("skip down-ready: only our contract says how fast")


def as_body(prices):
    return "[" + ",".join(f'{{"storeId":{store},"price":{price}}}' for store, price in prices) + "]"


def is_operation(span, name):
    return re.fullmatch(rf"FruitService[.#]{name}", span["name"]) is not None


def has_ids(span):
    """A service may continue an all-zero trace id, and the collector then writes a span without one. It belongs to no trace."""
    return span.get("traceId") and span.get("spanId")


def is_server(span):
    return span.get("kind") in (2, "SPAN_KIND_SERVER") or any(
        a["key"] == "span_kind" and a["value"].get("stringValue") == "server" for a in span.get("attributes", []))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("base", help="for example http://service:8080")
    parser.add_argument("--live", default="/health/live")
    parser.add_argument("--ready", default="/health/ready")
    parser.add_argument("--traces", help="the file that the collector writes; without it no trace is checked")
    parser.add_argument("--service-name", help="what service.name must be")
    parser.add_argument("--private-key", help="the PEM file that signs the tokens")
    parser.add_argument("--issuer")
    parser.add_argument("--audience")
    parser.add_argument("--public-only", action="store_true", help="skip what the public application lacks")
    parser.add_argument("--database-down", action="store_true", help="only the health checks, while the database is paused")
    parser.add_argument("--record", action="store_true", help="write answers.json from the public application, on fresh data")
    options = parser.parse_args()
    if options.record:
        return record(Service(options.base))
    if not (options.public_only or options.database_down or (options.private_key and options.issuer and options.audience)):
        parser.error("--private-key, --issuer and --audience are needed, or --public-only")
    tests = Tests(options)
    tests.run_database_down() if options.database_down else tests.run()
    print(f"{tests.passed} passed, {tests.failed} failed")
    sys.exit(1 if tests.failed or not tests.passed else 0)


if __name__ == "__main__":
    main()
