"""Runs inside the tools container for measure.py: waits for a service, sends the load and reads the kernel's counters."""
import base64
import http.client
import json
import pathlib
import subprocess
import sys
import time

sys.path.append("/tests")
import keys

GROUPS = pathlib.Path("/host/cgroup")


def topology() -> list[list[int]]:
    """The threads of each processor core."""
    def numbers(text: str) -> list[int]:
        ends = [part.split("-") for part in text.strip().split(",")]
        return [number for end in ends for number in range(int(end[0]), int(end[-1]) + 1)]

    files = pathlib.Path("/sys/devices/system/cpu").glob("cpu[0-9]*/topology/thread_siblings_list")
    return sorted({tuple(numbers(file.read_text())) for file in files})


def first_answer(host: str, port: int, path: str, seconds: float) -> dict:
    """Asks every millisecond, and gives the moment of the first good answer. `path` must return all fruits."""
    end = time.monotonic() + seconds
    error = "no try"
    print("asking", flush=True)
    while time.monotonic() < end:
        connection = http.client.HTTPConnection(host, port, timeout=2)
        try:
            connection.request("GET", path)
            answer = connection.getresponse()
            body = answer.read()
            now = time.time_ns()
            if answer.status == 200 and len(json.loads(body)) >= 10:
                return {"answered_ns": now}
            error = f"status {answer.status}"
        except (OSError, http.client.HTTPException, ValueError) as problem:
            error = repr(problem)
        finally:
            connection.close()
        time.sleep(0.001)
    return {"error": error}


class Counters:
    """The counters of the control group of one process, in version 1 or 2 of the kernel's interface."""

    def __init__(self, process: int):
        lines = pathlib.Path(f"/proc/{process}/cgroup").read_text().splitlines()
        paths = {name: path for _, names, path in (line.split(":", 2) for line in lines) for name in names.split(",")}
        self.process = process
        self.version = 1 if "memory" in paths else 2
        if self.version == 1:
            self.memory, self.cpu, self.usage = (GROUPS / name / paths[name].lstrip("/") for name in ("memory", "cpu", "cpuacct"))
        else:
            self.memory = self.cpu = self.usage = GROUPS / paths[""].lstrip("/")

    def table(self, file: pathlib.Path) -> dict[str, int]:
        return {key: int(value) for key, value in (line.split() for line in file.read_text().splitlines())}

    def cpu_us(self) -> float:
        if self.version == 1:
            return int((self.usage / "cpuacct.usage").read_text()) / 1000
        return self.table(self.cpu / "cpu.stat")["usage_usec"]

    def throttled(self) -> int:
        return self.table(self.cpu / "cpu.stat")["nr_throttled"]

    def memory_now(self) -> int:
        return int((self.memory / ("memory.usage_in_bytes" if self.version == 1 else "memory.current")).read_text())

    def memory_peak(self) -> int:
        return int((self.memory / ("memory.max_usage_in_bytes" if self.version == 1 else "memory.peak")).read_text())

    def parts(self) -> dict[str, int]:
        """Memory of the program itself, file pages, and the program's proportional share."""
        table = self.table(self.memory / "memory.stat")
        old = self.version == 1
        rollup = pathlib.Path(f"/proc/{self.process}/smaps_rollup").read_text()
        share = next(int(line.split()[1]) * 1024 for line in rollup.splitlines() if line.startswith("Pss:"))
        return {"anonymous": table["rss" if old else "anon"], "file": table["cache" if old else "file"], "pss": share}


def attack(targets: str, rate: int, seconds: float) -> dict:
    results = subprocess.run(["vegeta", "attack", "-format=json", f"-rate={rate}", f"-duration={seconds}s", "-timeout=5s"],
                             input=targets.encode(), capture_output=True, check=True)
    report = subprocess.run(["vegeta", "report", "-type=json"], input=results.stdout, capture_output=True, check=True)
    return json.loads(report.stdout)


def targets(base: str, token: str, prices: dict) -> str:
    """Ten requests that repeat: seven read one fruit, two read all, one replaces prices by the same prices."""
    names = list(prices)
    lines = []
    for turn, name in enumerate(names):
        for step in range(7):
            lines.append({"method": "GET", "url": f"{base}/fruits/{names[(turn + step) % len(names)]}"})
        lines += [{"method": "GET", "url": f"{base}/fruits"}] * 2
        body = base64.b64encode(json.dumps(prices[name]).encode()).decode()
        lines.append({"method": "PUT", "url": f"{base}/fruits/{name}/prices", "body": body,
                      "header": {"Authorization": [f"Bearer {token}"], "Content-Type": ["application/json"]}})
    return "\n".join(map(json.dumps, lines)) + "\n"


def run(host: str, port: int, process: int, issuer: str, audience: str, idle: float, warm: float, load: float,
        rate: int) -> dict:
    counters = Counters(process)
    time.sleep(idle / 2)
    before, start = counters.cpu_us(), time.monotonic()
    time.sleep(idle / 2)
    idle_cpu = (counters.cpu_us() - before) / (time.monotonic() - start) / 1e6
    idle_memory = counters.memory_now()

    connection = http.client.HTTPConnection(host, port, timeout=5)
    connection.request("GET", "/fruits")
    fruits = json.loads(connection.getresponse().read())
    connection.close()
    prices = {fruit["name"]: [{"storeId": price["store"]["id"], "price": price["price"]} for price in fruit["storePrices"]]
              for fruit in fruits}
    token = keys.Issuer(keys.load("/run/bench/private.pem"), issuer, audience).token()
    requests = targets(f"http://{host}:{port}", token, prices)

    warming = attack(requests, rate, warm)
    before, throttled = counters.cpu_us(), counters.throttled()
    report = attack(requests, rate, load)
    used = counters.cpu_us() - before
    good = report["status_codes"].get("200", 0)
    return {
        "cgroup_version": counters.version, "idle_memory_bytes": idle_memory, "idle_cpu_cores": idle_cpu,
        "memory_peak_bytes": counters.memory_peak(), "loaded_memory": counters.parts(),
        "cpu_us_per_request": used / max(good, 1), "throttled_periods": counters.throttled() - throttled,
        "warm_up_failed": warming["requests"] - warming["status_codes"].get("200", 0), "warm_up_99th_ms": warming["latencies"]["99th"] / 1e6,
        "requests": report["requests"], "good": good, "status_codes": report["status_codes"], "errors": report["errors"],
        "sent_per_second": report["rate"],
        "latency_ms": {name: report["latencies"][name] / 1e6 for name in ("50th", "99th", "max")},
    }


def server_spans() -> int:
    """How many server spans the collector wrote, so that a service that drops spans under load shows up."""
    def is_server(span: dict) -> bool:
        return span.get("kind") == 2 or any(a["key"] == "span_kind" and a["value"].get("stringValue") == "server" for a in span.get("attributes", []))

    with open("/run/bench/traces.jsonl", encoding="utf-8") as file:
        return sum(is_server(span) for line in file if line.strip() for resource in json.loads(line).get("resourceSpans", [])
                   for scope in resource.get("scopeSpans", []) for span in scope.get("spans", []))


if __name__ == "__main__":
    command = {"topology": topology, "first_answer": first_answer, "run": run, "server_spans": server_spans}[sys.argv[1]]
    print(json.dumps(command(**json.loads(sys.argv[2]))), flush=True)
