"""An in-memory service that keeps the contract. It proves the checks when no real service is at hand. It is no rival and is never measured."""
import copy
import json
import random
import re
import secrets
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import unquote

PARENT = re.compile(r"00-(?!0{32})([0-9a-f]{32})-(?!0{16})([0-9a-f]{16})-([0-9a-f]{2})")


class Fake(ThreadingHTTPServer):
    daemon_threads = True

    def __init__(self, issuer, traces):
        super().__init__(("127.0.0.1", 0), Handler)
        self.issuer, self.traces, self.down, self.lock = issuer, traces, False, threading.RLock()
        answers = json.loads(Path(__file__).with_name("answers.json").read_text(encoding="utf-8"))
        self.fruits = {fruit["name"]: fruit for fruit in answers[0]["answer"]["body"]}
        self.stores = {price["store"]["id"]: price["store"] for fruit in self.fruits.values() for price in fruit["storePrices"]}
        self.base = f"http://127.0.0.1:{self.server_port}"
        threading.Thread(target=self.serve_forever, daemon=True).start()

    def write(self, spans):
        line = {"resourceSpans": [{"resource": {"attributes": [{"key": "service.name", "value": {"stringValue": "fake"}}]},
                                   "scopeSpans": [{"spans": spans}]}]}
        with self.lock, open(self.traces, "a", encoding="utf-8") as file:
            file.write(json.dumps(line) + "\n")


class Handler(BaseHTTPRequestHandler):
    protocol_version, wbufsize = "HTTP/1.1", 65536

    def log_message(self, *_):
        pass

    def handle_any(self):
        self.operation, self.statements, start = None, 0, time.time_ns()
        body = self.rfile.read(int(self.headers.get("Content-Length") or 0))
        status, answer = self.route(self.command, self.path, body)
        self.trace(start)
        data = b"" if answer is None else json.dumps(answer, ensure_ascii=False).encode()
        self.send_response(status)
        if data:
            self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    do_GET = do_POST = do_PUT = do_DELETE = handle_any

    def trace(self, start):
        sent = self.headers.get("traceparent") or ""
        if sent.startswith(f"00-{'0' * 32}-"):  # As a real service did: the collector writes no all-zero id.
            return self.server.write([{"spanId": secrets.token_hex(8), "name": "lost", "startTimeUnixNano": str(start)}])
        known = PARENT.fullmatch(sent)
        if not (int(known[3], 16) & 1 if known else random.random() < 0.1):
            return
        trace, parent = (known[1], known[2]) if known else (secrets.token_hex(16), "")
        spans = []

        def span(name, above, kind):
            # Reads give a kind. Writes give only the attribute, as one exporter does.
            sort = {"kind": kind} if self.command == "GET" else {"attributes": [
                {"key": "span_kind", "value": {"stringValue": {1: "internal", 2: "server", 3: "client"}[kind]}}]}
            spans.append(sort | {"traceId": trace, "spanId": secrets.token_hex(8), "parentSpanId": above, "name": name,
                          "startTimeUnixNano": str(start), "endTimeUnixNano": str(time.time_ns())})
            return spans[-1]["spanId"]
        above = span(f"{self.command} /fruits", parent, 2)
        if self.operation:
            above = span(f"FruitService.{self.operation}", above, 1)
        for _ in range(self.statements):
            span("SQL", above, 3)
        self.server.write(spans)

    def route(self, method, path, body):
        if path in ("/health/live", "/health/ready"):
            return (503 if self.server.down and path.endswith("ready") else 200), None
        parts = [unquote(part) for part in path.split("/")[1:]]
        if parts[0] != "fruits" or len(parts) > 3 or (len(parts) == 3 and parts[2] != "prices"):
            return 404, None
        found = {(1, "GET"): self.list, (1, "POST"): self.create, (2, "GET"): self.one, (3, "PUT"): self.replace}.get((len(parts), method))
        if not found:
            return 405, None
        with self.server.lock:
            return copy.deepcopy(found(body, *parts[1:2]))

    def run(self, operation, statements):
        self.operation, self.statements = operation, statements

    def json(self, body):
        """The status and the parsed body."""
        if (self.headers.get("Content-Type") or "").split(";")[0] != "application/json":
            return 415, None
        try:
            return 200, json.loads(body)
        except ValueError:
            return 400, None

    def list(self, _):
        self.run("getAllFruits", 1)
        return 200, list(self.server.fruits.values())

    def one(self, _, name):
        self.run("getFruitByName", 1)
        return (200, self.server.fruits[name]) if name in self.server.fruits else (404, None)

    def create(self, body):
        status, given = self.json(body)
        if status != 200:
            return status, None
        name = given.get("name")
        if not isinstance(name, str) or not name.strip():
            return 400, None
        self.run("createFruit", 1)
        fruits = self.server.fruits
        if name in fruits:
            return 409, None
        fruits[name] = {"id": len(fruits) + 1, "name": name}
        if given.get("description"):
            fruits[name]["description"] = given["description"]
        return 200, fruits[name]

    def replace(self, body, name):
        if self.server.issuer.kind(self.headers.get("Authorization")) != "good":
            return 401, None
        status, prices = self.json(body)
        if status != 200:
            return status, None
        if any(not isinstance(price.get("price"), (int, float)) or price["price"] < 0 for price in prices):
            return 400, None
        self.run("replacePrices", 4)
        if name not in self.server.fruits:
            return 404, None
        stores = [price["storeId"] for price in prices]
        if len(set(stores)) < len(stores) or not set(stores) <= self.server.stores.keys():
            return 409, None
        fruit = {key: value for key, value in self.server.fruits[name].items() if key != "storePrices"}
        if prices:
            fruit["storePrices"] = [{"store": self.server.stores[price["storeId"]], "price": price["price"]} for price in prices]
        self.server.fruits[name] = fruit
        return 200, fruit
