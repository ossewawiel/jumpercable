"""Starts the program of the first stage, asks it over HTTP, and stops it with a signal while a request is on its way."""
import http.client
import json
import os
import signal
import socket
import subprocess
import sys
import threading
import time

program = sys.argv[1]
windows = os.name == "nt"
ask = signal.CTRL_BREAK_EVENT if windows else signal.SIGTERM
faults = []


def check(name, holds, seen=""):
    print("ok  " if holds else "FAIL", name)
    if not holds:
        faults.append(name)
        print("    saw:", seen)


def free_port():
    with socket.socket() as one:
        one.bind(("127.0.0.1", 0))
        return one.getsockname()[1]


def start(port, *arguments):
    flags = subprocess.CREATE_NEW_PROCESS_GROUP if windows else 0
    return subprocess.Popen([program, f"--server.port={port}", *arguments], stdout=subprocess.PIPE, stderr=subprocess.PIPE, creationflags=flags)


def request(port, method, path, body=None, headers=None):
    connection = http.client.HTTPConnection("127.0.0.1", port, timeout=10)
    try:
        connection.request(method, path, body, headers or {})
        answer = connection.getresponse()
        return answer.status, answer.read(), answer.getheader("content-type")
    finally:
        connection.close()


def until_it_answers(port, running):
    for _ in range(200):
        assert running.poll() is None, running.stderr.read()
        try:
            return request(port, "GET", "/health/live")
        except OSError:
            time.sleep(0.05)
    raise AssertionError("no answer")


port = free_port()
running = start(port)
try:
    check("the process is live", until_it_answers(port, running)[0] == 200)
    status, body, kind = request(port, "GET", "/orders/ann")
    check("a route answers with JSON", (status, json.loads(body), kind) == (200, {"id": 7, "customer": "ann", "lines": [{"sku": "a-1", "quantity": 2}]}, "application/json"), (status, body, kind))
    check("an empty optional is 404", request(port, "GET", "/orders/bob")[0] == 404)
    as_json = {"content-type": "application/json"}
    seen = request(port, "POST", "/orders", json.dumps({"customer": "bj\u00f8rn", "lines": [{"sku": "b", "quantity": 1}]}), as_json)
    check("a body goes in and comes back", seen[0] == 200 and json.loads(seen[1])["customer"] == "bj\u00f8rn", seen)
    seen = request(port, "POST", "/orders", '{"customer": " ", "lines": []}', as_json)
    check("each wrong field is named", seen[0] == 400 and [one["field"] for one in json.loads(seen[1])["errors"]] == ["customer", "lines"], seen)

    late = {}
    waiter = threading.Thread(target=lambda: late.update(seen=request(port, "GET", "/later/ann")))
    waiter.start()
    time.sleep(0.3)
    running.send_signal(ask)
    out, err = running.communicate(timeout=20)
    waiter.join()
    check("a request on its way gets its answer during the stop", late["seen"][0] == 200 and json.loads(late["seen"][1])["id"] == 3, late)
    check("the program ends with 0 and no complaint", running.returncode == 0 and err == b"", (running.returncode, err))
    lines = [json.loads(line) for line in out.splitlines()]
    check("every line of the log is JSON, and no request that went well has one", len(lines) <= 6 and lines[-1]["message"] == "stopped", out)
finally:
    if running.poll() is None:
        running.kill()

with socket.socket() as taken:
    # The connections of the first program still wait for late bytes. On Linux they keep the port without this option.
    taken.setsockopt(socket.SOL_SOCKET, socket.SO_EXCLUSIVEADDRUSE if windows else socket.SO_REUSEADDR, 1)
    taken.bind(("", port))
    taken.listen()
    second = start(port)
    out, err = second.communicate(timeout=20)
    check("a port that is taken ends the start with 1 and its number", second.returncode == 1 and b"JUMPER-HTTP-0003" in err and str(port).encode() in err, (second.returncode, err))

sys.exit(1 if faults else 0)
