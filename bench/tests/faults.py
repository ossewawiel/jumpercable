"""Planted faults. A proxy stands before a correct service and breaks one promise per fault. acceptance.py must then fail on the
check that the fault aims at.

  python faults.py --fake                                   every fault, on the in-memory service of fake.py
  python faults.py http://service:8080 [arguments of acceptance.py]
  python faults.py http://service:8080 ... --database-down  only the health faults, while the database is paused

--fault NAME runs one fault. Run the faults on data that you throw away: each run adds fruits.
"""
import argparse
import http.client
import json
import random
import re
import secrets
import subprocess
import sys
import tempfile
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from types import SimpleNamespace
from urllib.parse import urlsplit

import keys
from acceptance import has_ids, is_server
from fake import Fake

LIST, FRUIT, PRICES = r"/fruits", r"/fruits/[^/]+", r"/fruits/[^/]+/prices"
FAULTS = {}


def fault(name, aim, group="public", before=None, after=None, spans=None):
    """before(proxy, request) may change the request or return an answer. after(proxy, request, answer) may change the answer.
    spans(spans of one trace) returns the spans to keep."""
    FAULTS[name] = SimpleNamespace(name=name, aim=aim, group=group, before=before, after=after, spans=spans)


def answer(status, body=b"", media="application/json"):
    return SimpleNamespace(status=status, body=body if isinstance(body, bytes) else json.dumps(body).encode(), media=media)


def on(method, path, change, status=None):
    """Runs change(proxy, request, x) for one route, and only for answers with this status."""
    def hook(proxy, request, got=None):
        if request.method == method and re.fullmatch(path, request.path) and (status is None or got.status == status):
            return change(proxy, request, got)
    return hook


def edit(method, path, change):
    """Changes the JSON of a 200."""
    def hook(proxy, request, got):
        body = json.loads(got.body)
        got.body = json.dumps(change(body) or body).encode()
    return on(method, path, hook, 200)


def named(fruits, name):
    return next(fruit for fruit in fruits if fruit["name"] == name)


def turn_into(status, body=b""):
    return lambda proxy, request, got: vars(got).update(status=status, body=body, media="application/json")


# The answers of the public routes.
fault("list-lacks-a-field", "list", after=edit("GET", LIST, lambda b: b[0]["storePrices"][0]["store"]["address"].pop("city") and None))
fault("list-price-as-text", "list", after=edit("GET", LIST, lambda b: b[0]["storePrices"][0].update(price="1.29")))
fault("list-price-rounded", "list", after=edit("GET", LIST, lambda b: b[0]["storePrices"][0].update(price=1.2899999)))
fault("list-lacks-a-fruit", "list", after=edit("GET", LIST, lambda b: b.remove(named(b, "Kiwi"))))
fault("list-lacks-a-price", "list", after=edit("GET", LIST, lambda b: named(b, "Pear")["storePrices"].pop() and None))
fault("list-has-a-fruit-twice", "list", after=edit("GET", LIST, lambda b: b.append(named(b, "Kiwi"))))
fault("list-in-the-wrong-media-type", "list", after=on("GET", LIST, lambda p, r, a: setattr(a, "media", "text/plain"), 200))
fault("list-skips-fruits-without-prices", "new-fruits-in-list",
      after=edit("GET", LIST, lambda b: [fruit for fruit in b if fruit.get("storePrices")]))
fault("list-shows-empty-prices", "new-fruits-in-list",
      after=edit("GET", LIST, lambda b: [{"storePrices": []} | fruit for fruit in b]))
fault("fruit-is-another", "fruit-Pear", after=edit("GET", FRUIT, lambda b: b.update(id=1) if b["name"] == "Pear" else None))
fault("fruit-has-one-price", "fruit-Apple", after=edit("GET", FRUIT, lambda b: b.update(storePrices=b.get("storePrices", [])[:1])))
fault("unknown-name-has-a-body", "unknown-name", after=on("GET", FRUIT, turn_into(404, b'{"error":"unknown"}'), 404))
fault("unknown-name-is-null", "unknown-name", after=on("GET", FRUIT, turn_into(200, b"null"), 404))
fault("name-ignores-case", "name-in-lower-case",
      before=on("GET", FRUIT, lambda p, r, _: setattr(r, "path", r.path.replace("/apple", "/Apple"))))
fault("new-fruit-has-null", "post-without-description", after=edit("POST", LIST, lambda b: {"description": None} | b))
fault("new-fruit-has-empty-text", "post-empty-description", after=edit("POST", LIST, lambda b: {"description": ""} | b))
fault("new-fruit-lacks-its-id", "post-with-description", after=edit("POST", LIST, lambda b: b.pop("id") and None))
fault("new-fruit-takes-the-id-it-is-given", "post-own-id",
      after=on("POST", LIST, lambda p, r, a: setattr(a, "body", re.sub(rb'"id": ?\d+', b'"id":1', a.body)) if b'"id":1' in r.body else None))
fault("new-fruit-loses-its-description", "new-fruits-read",
      after=edit("GET", FRUIT, lambda b: b.pop("description", None) and None if b["name"].startswith("Kaki") else None))
for case, status in (("broken-json", 500), ("no-body", 500), ("missing-name", 500), ("null-name", 500), ("empty-name", 200), ("blank-name", 200)):
    fault(f"{case}-gives-{status}", case, after=on("POST", LIST, lambda p, r, a, case=case, status=status:
          turn_into(status, b"{}")(p, r, a) if p.is_case(case, r) else None, 400))
fault("any-media-type", "wrong-media-type", before=on("POST", LIST, lambda p, r, _: r.headers.update({"Content-Type": "application/json"})))
fault("taken-name-gives-200", "taken-name",
      after=on("POST", LIST, lambda p, r, a: turn_into(200, b"{}")(p, r, a) if a.status >= 400 and b'"Apple"' in r.body else None))


def taken_name_saved(proxy, request, got):
    if request.method == "POST" and b'"Apple"' in request.body:
        proxy.state["taken"] = True
    elif proxy.state.get("taken") and request.path == "/fruits/Apple":
        got.body = got.body.replace(b"Hearty fruit", b"Taken")


fault("taken-name-is-saved", "taken-name", after=taken_name_saved)
fault("unknown-method-gives-404", "delete-fruits", after=on("DELETE", LIST, turn_into(404)))
fault("live-is-lost", "live", after=lambda p, r, a: turn_into(404)(p, r, a) if r.path == p.live else None)
fault("ready-never", "ready", after=lambda p, r, a: turn_into(503)(p, r, a) if r.path == p.ready else None)


# Our route.
def put_prices(change, status=None):
    return on("PUT", PRICES, change, status)


def half_applied(proxy, request, got):
    """Saves what is valid in the refused list."""
    if got.status in (400, 409):
        prices = {}
        for price in json.loads(request.body):
            if 1 <= price["storeId"] <= 8 and (price.get("price") or -1) >= 0:
                prices.setdefault(price["storeId"], price)
        proxy.save(request, list(prices.values()))


def only_for(marker, change):
    return lambda p, r, a=None: change(p, r, a) if marker(r) else None


def two_of_the_same(request):
    stores = re.findall(rb'"storeId":(\d+)', request.body)
    return len(set(stores)) < len(stores)


fault("refused-negative-half-applied", "prices-negative-price", "ours", after=put_prices(only_for(lambda r: b":-" in r.body, half_applied)))
fault("refused-missing-half-applied", "prices-missing-price", "ours",
      after=put_prices(only_for(lambda r: b"5}" in r.body or b"null" in r.body, half_applied), 400))
fault("refused-store-half-applied", "prices-unknown-store", "ours", after=put_prices(only_for(lambda r: b":999" in r.body, half_applied), 409))
fault("refused-twice-half-applied", "prices-store-twice", "ours", after=put_prices(only_for(two_of_the_same, half_applied), 409))
fault("refused-store-empties", "prices-unknown-store", "ours",
      after=put_prices(only_for(lambda r: b":999" in r.body, lambda p, r, a: p.save(r, [])), 409))
fault("store-twice-keeps-the-last", "prices-store-twice", "ours", before=put_prices(lambda p, r, _: setattr(
      r, "body", json.dumps(list({price["storeId"]: price for price in json.loads(r.body)}.values())).encode()) if two_of_the_same(r) else None))
fault("unknown-store-gives-404", "prices-unknown-store", "ours", after=put_prices(only_for(lambda r: b":999" in r.body, turn_into(404)), 409))
fault("negative-price-gives-409", "prices-negative-price", "ours", after=put_prices(only_for(lambda r: b":-" in r.body, turn_into(409)), 400))
fault("missing-price-is-zero", "prices-missing-price", "ours", before=put_prices(lambda p, r, _: setattr(
      r, "body", r.body.replace(b'"storeId":5}', b'"storeId":5,"price":0}').replace(b"null", b"0"))))
fault("unknown-fruit-gives-200", "prices-unknown-fruit", "ours", after=put_prices(turn_into(200, b"{}"), 404))
fault("broken-prices-give-500", "prices-broken-json", "ours",
      after=put_prices(only_for(lambda r: not r.body.endswith(b"]"), turn_into(500)), 400))
fault("prices-in-any-media-type", "prices-wrong-media-type", "ours",
      before=put_prices(lambda p, r, _: r.headers.update({"Content-Type": "application/json"})))
fault("prices-unknown-method-gives-404", "prices-unknown-method", "ours", after=on("DELETE", PRICES, turn_into(404)))
fault("prices-are-not-saved", "prices-replace", "ours",
      after=put_prices(lambda p, r, a: p.save(r, [{"storeId": 1, "price": 1}]), 200))


def merged(proxy, request, _):
    """Adds the new prices and never deletes an old one."""
    kept = proxy.state.setdefault(request.path, {})
    if proxy.issuer.kind(request.headers.get("Authorization")) == "good" and request.body.endswith(b"]"):
        given = json.loads(request.body)
        if given and not two_of_the_same(request) and all(p["storeId"] < 9 and (p.get("price") or 0) >= 0 for p in given):
            kept |= {price["storeId"]: price for price in given}
            request.body = json.dumps(list(kept.values())).encode()


fault("old-prices-stay", "prices-replace", "ours", before=put_prices(merged))
fault("empty-list-refused", "prices-empty", "ours", after=put_prices(only_for(lambda r: r.body == b"[]", turn_into(400)), 200))
fault("empty-list-ignored", "prices-empty", "ours",
      before=put_prices(lambda p, r, _: answer(200, p.call(SimpleNamespace(
          method="GET", path=r.path.removesuffix("/prices"), headers={}, body=b"")).body) if r.body == b"[]" else None))
fault("empty-list-shows", "prices-empty", "ours", after=edit("PUT", PRICES, lambda b: {"storePrices": []} | b))


def crowd(proxy, request, act):
    with proxy.lock:
        proxy.state["busy"] = proxy.state.get("busy", 0) + 1
        crowded = proxy.state["busy"] > 1
    time.sleep(0.01)
    try:
        got = proxy.call(request)
        return act(got) if crowded else got
    finally:
        with proxy.lock:
            proxy.state["busy"] -= 1


def mixed(proxy, request, _):
    """Two writers at once leave a mix of both lists, though each hears that its own list is saved."""
    def act(got):
        prices = json.loads(request.body)
        proxy.save(request, prices[:-1] + [prices[-1] | {"price": 0.01}])
        return got
    return crowd(proxy, request, act)


fault("concurrent-writers-refused", "prices-concurrent", "ours", before=put_prices(lambda p, r, _: crowd(p, r, lambda got: answer(409))))
fault("concurrent-writers-mixed", "prices-concurrent", "ours", before=put_prices(mixed))


def other_fruit_hit(proxy, request, got):
    if request.method == "PUT":
        proxy.state["hit"] = True
    elif proxy.state.get("hit") and request.path == "/fruits":
        got.body = json.dumps([fruit | {"storePrices": []} if fruit["name"] == "Kiwi" else fruit for fruit in json.loads(got.body)]).encode()


fault("other-fruits-lose-their-prices", "seed-unchanged", "ours", after=other_fruit_hit)


def accepts(*kinds):
    def hook(proxy, request, _):
        if not kinds or proxy.issuer.kind(request.headers.get("Authorization")) in kinds:
            request.headers["Authorization"] = proxy.issuer.good()
    return put_prices(hook)


for kind in ("alg-none", "wrong-issuer", "wrong-audience", "expired", "just-expired", "symmetric", "no-exp", "no-issuer", "no-audience", "wrong-key",
             "garbage", "missing", "no-scheme"):
    fault(f"accepts-{kind}", f"token-{kind}", "ours", before=accepts(kind))
fault("accepts-any-token", "token-wrong-key", "ours", before=accepts())
fault("refused-token-still-saves", "token-expired", "ours",
      after=put_prices(only_for(lambda r: r.body.endswith(b"]"), lambda p, r, a: p.save(r, json.loads(r.body))), 401))
fault("bad-token-gives-403", "token-missing", "ours", after=put_prices(turn_into(403), 401))
fault("good-token-refused", "token-good", "ours", before=put_prices(lambda p, r, _: answer(401)))
fault("body-before-token", "token-before-body", "ours",
      after=put_prices(only_for(lambda r: not r.body.endswith(b"]"), turn_into(400)), 401))


# Traces.
def flagged(old, new):
    def hook(proxy, request, _):
        sent = request.headers.get("traceparent", "")
        if len(sent) == 55 and sent.endswith(old):
            request.headers["traceparent"] = sent[:-2] + new
    return hook


def unmarked(flag, chance=1.0):
    def hook(proxy, request, _):
        if "traceparent" not in request.headers and random.random() < chance:
            request.headers["traceparent"] = f"00-{secrets.token_hex(16)}-{secrets.token_hex(8)}-{flag}"
    return hook


def other_parent(proxy, request, _):
    sent = request.headers.get("traceparent", "")
    if len(sent) == 55:
        request.headers["traceparent"] = f"{sent[:36]}{secrets.token_hex(8)}{sent[52:]}"


def of_service(span):
    return re.match(r"FruitService[.#]", span["name"])


def no_operation(spans):
    """Leaves the operation out and hangs its children on the span above, as a service without that span would."""
    gone = {span["spanId"]: span["parentSpanId"] for span in spans if of_service(span)}
    return [span | {"parentSpanId": gone.get(span.get("parentSpanId"), span.get("parentSpanId"))} for span in spans if span["spanId"] not in gone]


def one_statement(spans):
    others = [span for span in spans if not is_server(span) and not of_service(span)]
    return [span for span in spans if span not in others[1:]]


fault("traceparent-ignored", "trace-getAllFruits", "traces", before=lambda p, r, _: r.headers.pop("traceparent", None) and None)
fault("parent-is-another", "trace-getFruitByName", "traces", before=other_parent)
fault("sampled-flag-dropped", "trace-createFruit", "traces", before=flagged("01", "00"))
fault("sampled-flag-forced", "trace-unsampled", "traces", before=flagged("00", "01"))
fault("samples-everything", "trace-ratio", "traces", before=unmarked("01"))
fault("samples-nothing", "trace-ratio", "traces", before=unmarked("00"))
fault("samples-twice-as-much", "trace-ratio", "traces", before=unmarked("01", 0.12))
fault("malformed-traceparent-gives-400", "trace-malformed", "traces",
      before=lambda p, r, _: answer(400) if len(r.headers.get("traceparent", "1" * 55)) != 55 else None)
fault("operation-has-no-span", "trace-getFruitByName", "traces", spans=no_operation)
fault("operation-hangs-loose", "trace-createFruit", "traces",
      spans=lambda spans: [span | {"parentSpanId": "f" * 16} if of_service(span) else span for span in spans])
fault("no-server-span", "trace-getAllFruits", "traces", spans=lambda spans: [span for span in spans if not is_server(span)])
fault("statements-have-no-span", "trace-getAllFruits", "traces",
      spans=lambda spans: [span for span in spans if is_server(span) or of_service(span)])
fault("no-span-is-a-server-span", "trace-getAllFruits", "traces",
      spans=lambda spans: [span | {"kind": 1, "attributes": []} for span in spans])
fault("one-span-for-the-transaction", "trace-replacePrices", "our traces", spans=one_statement)
fault("wrong-service-name", "trace-service-name", "traces", spans=lambda spans: [span | {"service": "another"} for span in spans])

# While the database is down.
fault("live-asks-the-database", "down-live", "down", after=lambda p, r, a: turn_into(503)(p, r, a) if r.path == p.live else None)
fault("live-waits-for-the-database", "down-live", "down", before=lambda p, r, _: time.sleep(1.5) if r.path == p.live else None)
fault("ready-always", "down-ready", "our down", after=lambda p, r, a: turn_into(200)(p, r, a) if r.path == p.ready else None)
fault("ready-waits", "down-ready", "our down", before=lambda p, r, _: time.sleep(2.5) if r.path == p.ready else None)


class Proxy(ThreadingHTTPServer):
    daemon_threads = True
    request_queue_size = 64

    def __init__(self, base, planted, issuer, live, ready):
        super().__init__(("127.0.0.1", 0), Handler)
        self.host, self.fault, self.issuer, self.live, self.ready = urlsplit(base).netloc, planted, issuer, live, ready
        self.state, self.lock, self.lines = {}, threading.Lock(), threading.local()
        threading.Thread(target=self.serve_forever, daemon=True).start()

    def is_case(self, case, request):
        body = request.body
        return {"broken-json": body.startswith(b"{") and not body.endswith(b"}"), "no-body": body == b"", "missing-name": b"Nameless" in body,
                "null-name": b":null" in body, "empty-name": b'"name":""' in body, "blank-name": b'"   "' in body}[case]

    def call(self, request):
        line = getattr(self.lines, "line", None)
        if line is None:
            line = self.lines.line = http.client.HTTPConnection(self.host, timeout=10)
        headers = {name: value for name, value in request.headers.items() if name.lower() not in ("host", "content-length", "connection")}
        line.request(request.method, request.path, request.body or (b"" if request.method in ("POST", "PUT") else None), headers)
        response = line.getresponse()
        return answer(response.status, response.read(), response.getheader("Content-Type"))

    def save(self, request, prices):
        self.call(SimpleNamespace(method="PUT", path=request.path, body=json.dumps(prices).encode(), headers={
            "Authorization": self.issuer.good(), "Content-Type": "application/json"}))


class Handler(BaseHTTPRequestHandler):
    protocol_version, wbufsize = "HTTP/1.1", 65536

    def log_message(self, *_):
        pass

    def handle_any(self):
        request = SimpleNamespace(method=self.command, path=self.path, headers=dict(self.headers.items()),
                                  body=self.rfile.read(int(self.headers.get("Content-Length") or 0)))
        proxy, planted = self.server, self.server.fault
        got = planted.before(proxy, request, None) if planted.before else None
        got = got or proxy.call(request)
        if planted.after:
            planted.after(proxy, request, got)
        self.send_response(got.status)
        if got.media and got.body:
            self.send_header("Content-Type", got.media)
        self.send_header("Content-Length", str(len(got.body)))
        self.end_headers()
        self.wfile.write(got.body)

    do_GET = do_POST = do_PUT = do_DELETE = handle_any


def bend(source, target, change, stop):
    """Copies new lines of the trace file and changes the spans of each trace on the way."""
    with open(source, "rb") as file:
        file.seek(0, 2)
        rest, waiting, last = b"", {}, time.monotonic()
        while not stop.is_set():
            *lines, rest = (rest + file.read()).split(b"\n")
            for line in filter(None, lines):
                for resource in json.loads(line)["resourceSpans"]:
                    attributes = resource["resource"]["attributes"]
                    name = next(a["value"]["stringValue"] for a in attributes if a["key"] == "service.name")
                    for scope in resource["scopeSpans"]:
                        for span in filter(has_ids, scope["spans"]):
                            waiting.setdefault(span["traceId"], []).append(span | {"service": name})
                last = time.monotonic()
            # A trace can arrive in several lines, so wait until the file is quiet.
            if waiting and time.monotonic() - last > 0.7:
                with open(target, "a", encoding="utf-8") as out:
                    for spans in waiting.values():
                        for span in change(spans):
                            out.write(json.dumps({"resourceSpans": [{
                                "resource": {"attributes": [{"key": "service.name", "value": {"stringValue": span["service"]}}]},
                                "scopeSpans": [{"spans": [span]}]}]}) + "\n")
                waiting = {}
            time.sleep(0.05)


def run(planted, options, passed):
    """Runs acceptance.py behind the proxy. Returns its exit code, the failed checks and its output."""
    proxy = Proxy(options.base, planted, options.keys, options.live, options.ready)
    traced = options.traces and "traces" in planted.group
    stop, folder = threading.Event(), tempfile.mkdtemp()
    traces = options.traces
    if traced and planted.spans:
        traces = Path(folder, "traces.jsonl")
        threading.Thread(target=bend, args=(options.traces, traces, planted.spans, stop), daemon=True).start()
    command = [sys.executable, Path(__file__).with_name("acceptance.py"), f"http://127.0.0.1:{proxy.server_port}", *passed]
    result = subprocess.run([*command, *(["--traces", traces] if traced else [])], capture_output=True, text=True)
    stop.set()
    proxy.shutdown()
    output = result.stdout + result.stderr
    return result.returncode, re.findall(r"^FAIL ([^ :]+)", output, re.M), output


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("base", nargs="?")
    parser.add_argument("--fake", action="store_true")
    parser.add_argument("--fault", choices=FAULTS)
    parser.add_argument("--live", default="/health/live")
    parser.add_argument("--ready", default="/health/ready")
    parser.add_argument("--public-only", action="store_true")
    parser.add_argument("--database-down", action="store_true")
    for name in ("--traces", "--service-name", "--private-key", "--issuer", "--audience"):
        parser.add_argument(name)
    options = parser.parse_args()
    if bool(options.base) == options.fake:
        parser.error("give either a base address or --fake")
    if options.fake:
        folder = Path(tempfile.mkdtemp())
        options.traces, options.service_name, options.private_key = str(folder / "all.jsonl"), "fake", str(keys.make(folder))
        options.issuer, options.audience = "tests", "fruits"
        Path(options.traces).touch()
    if not options.public_only and not (options.private_key and options.issuer and options.audience):
        parser.error("--private-key, --issuer and --audience are needed, or --public-only")
    options.keys = keys.Issuer(keys.load(options.private_key), options.issuer, options.audience) if options.private_key else None
    fake = Fake(options.keys, options.traces) if options.fake else None
    if fake:
        options.base = fake.base

    passed = [f"--{name.replace('_', '-')}={value}" for name in ("live", "ready", "service_name", "private_key", "issuer", "audience")
              if (value := getattr(options, name))] + ["--public-only"] * options.public_only
    caught = total = 0
    broken = False
    for down in ([False, True] if fake else [options.database_down]):
        groups = {"down"} if down else {"public"} | ({"traces"} if options.traces else set())
        if not options.public_only:
            groups |= {"our down"} if down else {"ours"} | ({"our traces"} if options.traces else set())
        chosen = [f for f in FAULTS.values() if f.group in groups and options.fault in (None, f.name)]
        if not chosen:
            continue
        if fake:
            fake.down = down
        arguments = passed + ["--database-down"] * down
        nothing = SimpleNamespace(before=None, after=None, spans=None, group="down" if down else "traces")
        code, _, output = run(nothing, options, arguments)
        print(output if code else f"ok     no fault: {output.splitlines()[-1]}", flush=True)
        if code:
            sys.exit("the service fails without a fault, so the faults prove nothing")
        for planted in chosen:
            code, failed, output = run(planted, options, arguments)
            good = code == 1 and planted.aim in failed
            caught, total, broken = caught + good, total + 1, broken or not good
            others = len(failed) - (planted.aim in failed)
            print(f"{'caught' if good else 'MISSED'} {planted.name}: {planted.aim}" + (f", and {others} more" if others else ""), flush=True)
            if not good:
                print(output)
    print(f"{caught} of {total} faults caught")
    sys.exit(1 if broken or not total else 0)


if __name__ == "__main__":
    main()
