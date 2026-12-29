#!/usr/bin/env python3
"""Builds, starts, tests and measures every service of services.json on equal terms. It needs Python 3.11 and Docker.

    python bench/measure.py                      the quick run: about a minute of measuring, after the builds and the tests
    python bench/measure.py --full               the run whose figures count. It takes most of an hour
    python bench/measure.py --services axum      only the named services
    python bench/measure.py --services original --tests-only     the tests against the public application

The result is one JSON file in bench/results/. Behind a proxy, BENCH_DOCKER_BUILD replaces the command `docker build`.
"""
import argparse
import contextlib
import datetime
import gzip
import json
import os
import pathlib
import platform
import re
import shlex
import statistics
import subprocess
import sys
import tarfile
import time
import uuid

BENCH = pathlib.Path(__file__).resolve().parent
POSTGRES = "postgres:17.9@sha256:2a0d0fe14825b0939f78a8cad5cd4e6aa68bf94d0e5dd96e24b6d23af4315545"
COLLECTOR = "otel/opentelemetry-collector:0.167.0@sha256:5aa3a4501ec3748a48ec7bc1558ce8803d8250f3f859cd8fbc789f3f771dac83"
TOOLS = "jumper-bench/tools"
PORT = 8080
MIB = 1024 * 1024
QUICK = {"repeats": 3, "idle_seconds": 1, "warm_seconds": 2, "load_seconds": 4}
FULL = {"repeats": 10, "idle_seconds": 60, "warm_seconds": 15, "load_seconds": 60}
METRICS = [  # Name, unit, and where a run holds it.
    ("memory_peak", "MiB", lambda run: run["memory_peak_bytes"] / MIB),
    ("memory_idle", "MiB", lambda run: run["idle_memory_bytes"] / MIB),
    ("memory_anonymous", "MiB", lambda run: run["loaded_memory"]["anonymous"] / MIB),
    ("memory_pss", "MiB", lambda run: run["loaded_memory"]["pss"] / MIB),
    ("cpu_per_request", "us", lambda run: run["cpu_us_per_request"]),
    ("cpu_idle", "% of a core", lambda run: run["idle_cpu_cores"] * 100),
    ("first_answer", "ms", lambda run: run["first_answer_ms"]),
    ("latency_p50", "ms", lambda run: run["latency_ms"]["50th"]),
    ("latency_p99", "ms", lambda run: run["latency_ms"]["99th"]),
    ("warm_up_p99", "ms", lambda run: run["warm_up_99th_ms"]),
]


def docker(*arguments: str, check: bool = True, text: str | None = None) -> str:
    done = subprocess.run(["docker", *arguments], input=text, capture_output=True, encoding="utf-8", errors="replace")
    if check and done.returncode:
        raise SystemExit(f"docker {' '.join(arguments[:6])} ...\n{done.stdout[-3000:]}{done.stderr[-3000:]}")
    return done.stdout.strip()


def logs(container: str) -> str:
    """The last lines of both streams."""
    return subprocess.run(["docker", "logs", "--tail", "40", container], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                          encoding="utf-8", errors="replace").stdout[-4000:]


def build(folder: pathlib.Path, tag: str) -> None:
    print(f"building {tag}", flush=True)
    command = shlex.split(os.environ.get("BENCH_DOCKER_BUILD", "docker build")) + ["-t", tag, str(folder)]
    done = subprocess.run(command, capture_output=True, encoding="utf-8", errors="replace")
    if done.returncode:
        raise SystemExit(f"{tag} does not build:\n{done.stdout[-4000:]}{done.stderr[-4000:]}")


def image_size(image: str) -> dict:
    """The size of all layers, unpacked and packed. We pack them here, so that the store of this Docker does not matter."""
    save = subprocess.Popen(["docker", "save", image], stdout=subprocess.PIPE)
    sizes, names = {}, []
    with tarfile.open(fileobj=save.stdout, mode="r|") as archive:
        for entry in archive:
            content = archive.extractfile(entry).read() if entry.isfile() else b""
            if entry.name == "manifest.json":
                names = json.loads(content)[0]["Layers"]
            elif not content.startswith(b"{"):  # The rest are descriptions.
                content = gzip.decompress(content) if content.startswith(b"\x1f\x8b") else content
                sizes[entry.name] = (len(content), len(gzip.compress(content, 6)))
    save.wait()
    return {"unpacked_bytes": sum(sizes[name][0] for name in names), "packed_bytes": sum(sizes[name][1] for name in names)}


def flags(environment: dict) -> list[str]:
    return [part for key, value in environment.items() for part in ("-e", f"{key}={value}")]


def pins(folder: pathlib.Path) -> list[str]:
    """Every line of a service's build files that fixes a version."""
    found = []
    for name in ("Dockerfile", "Cargo.toml", "CMakeLists.txt"):
        if (folder / name).exists():
            lines = (folder / name).read_text(encoding="utf-8").splitlines()
            found += [line.strip(" \\") for line in lines if re.search(r'^FROM|"=\d|==\d|https://|@v\d|EXACT|--snapshot|checkout', line)]
    return found


class Bench:
    def __init__(self, arguments: argparse.Namespace):
        self.arguments = arguments
        self.id = f"bench-{uuid.uuid4().hex[:8]}"
        self.issuer, self.audience = f"https://issuer.example/{self.id}", f"audience-{self.id}"
        self.databases = 0

    def __enter__(self) -> "Bench":
        docker("network", "create", self.id)
        docker("volume", "create", self.id)
        try:
            self.start_neighbours()
        except BaseException:
            self.__exit__()
            raise
        return self

    def __exit__(self, *_) -> None:
        for container in docker("ps", "-aq", "--filter", f"label=bench={self.id}", check=False).split():
            docker("rm", "-fv", container, check=False)
        docker("network", "rm", self.id, check=False)
        docker("volume", "rm", self.id, check=False)

    def container(self, name: str, *arguments: str) -> str:
        return docker("run", "-d", "--name", f"{self.id}-{name}", "--label", f"bench={self.id}", *arguments)

    def start_neighbours(self) -> None:
        volume = ("-v", f"{self.id}:/run/bench")
        self.container("tools", "--network", self.id, "--pid", "host", "--cgroupns", "host", "--cap-add", "SYS_PTRACE",
                       "-v", "/sys/fs/cgroup:/host/cgroup:ro", "-v", f"{BENCH / 'tools' / 'probe.py'}:/probe.py:ro",
                       "-v", f"{BENCH / 'tests'}:/tests:ro", "-e", "PYTHONDONTWRITEBYTECODE=1", *volume, TOOLS, "sleep", "infinity")
        docker("exec", f"{self.id}-tools", "sh", "-c",
               "python /tests/keys.py /run/bench && chmod 777 /run/bench && chmod 644 /run/bench/*.pem")
        self.cpus = self.share_out()
        self.container("database", "--network", self.id, "--network-alias", "database", *self.pinned("database"),
                       "-e", "POSTGRES_USER=fruits", "-e", "POSTGRES_PASSWORD=fruits", "-e", "POSTGRES_DB=seed",
                       "-v", f"{BENCH / 'service' / 'schema.sql'}:/docker-entrypoint-initdb.d/schema.sql:ro", POSTGRES)
        self.container("collector", "--network", self.id, "--network-alias", "collector", *self.pinned("others"), *volume,
                       "-v", f"{BENCH / 'service' / 'collector.yaml'}:/etc/otelcol/config.yaml:ro", COLLECTOR)
        docker("update", *self.pinned("others"), f"{self.id}-tools") if self.pinned("others") else None
        # A first start of PostgreSQL runs the schema on a private socket. Only the real server listens on TCP.
        for _ in range(300):
            if not subprocess.run(["docker", "exec", f"{self.id}-database", "pg_isready", "-qh", "127.0.0.1"],
                                  capture_output=True).returncode:
                return
            time.sleep(0.1)
        raise SystemExit("the database did not start:\n" + logs(f"{self.id}-database"))

    def share_out(self) -> dict:
        """Gives the service, the database and the rest their own processor cores, or at least their own threads."""
        cores = self.probe("topology")
        count = self.arguments.cpus
        if len(cores) >= count + 2:
            groups, own = cores, True
        else:
            groups, own = [[thread] for core in cores for thread in core], False
        if len(groups) < count + 2:
            print(f"This machine has {len(groups)} threads. Nothing is pinned, so the figures are worth little.")
            return {"service": "", "database": "", "others": "", "own_cores": False}

        def join(parts: list) -> str:
            return ",".join(str(thread) for part in parts for thread in part)

        # The service gets one thread of each core. The other thread of that core stays idle.
        rest = groups[count:]
        middle = 1 + (len(rest) - 2) // 2
        return {"service": ",".join(str(core[0]) for core in groups[:count]), "database": join(rest[:middle]),
                "others": join(rest[middle:]), "own_cores": own}

    def pinned(self, who: str) -> list[str]:
        return ["--cpuset-cpus", self.cpus[who]] if self.cpus[who] else []

    def probe(self, command: str, **arguments):
        answer = json.loads(docker("exec", f"{self.id}-tools", "python", "/probe.py", command, json.dumps(arguments)).splitlines()[-1])
        if isinstance(answer, dict) and "error" in answer:
            raise SystemExit(f"{command}: {answer['error']}")
        return answer

    def environment(self, entry: dict, database: str, label: str) -> dict:
        values = {"cpus": self.arguments.cpus, "database": database, "name": label}
        return {
            "PORT": PORT, "DATABASE_URL": f"postgresql://fruits:fruits@database:5432/{database}",
            "DATABASE_POOL_SIZE": self.arguments.pool, "TOKEN_ISSUER": self.issuer, "TOKEN_AUDIENCE": self.audience,
            "TOKEN_PUBLIC_KEY_FILE": "/run/bench/public.pem", "OTEL_EXPORTER_OTLP_ENDPOINT": "http://collector:4317",
            "OTEL_SERVICE_NAME": label, "OTEL_TRACES_SAMPLER_ARG": "0.1",
        } | {key: value.format(**values) for key, value in entry.get("environment", {}).items()}

    def limits(self) -> list[str]:
        return ["--cpus", str(self.arguments.cpus), *self.pinned("service"), "--memory", f"{self.arguments.memory}m",
                "--memory-swap", f"{self.arguments.memory}m", "--read-only", "--cap-drop", "ALL",
                "--security-opt", "no-new-privileges"]

    def container_start(self) -> float:
        """Milliseconds that Docker needs before a program runs. The time to the first answer of every service holds them too."""
        times = []
        for _ in range(5):
            container = self.container("empty", "--network", f"container:{self.id}-tools", *self.limits(), TOOLS, "date", "+%s%N")
            docker("wait", container)
            started = docker("inspect", "-f", "{{.State.StartedAt}}", container)
            times.append(int(docker("logs", container)) / 1e6 - milliseconds(started))
            docker("rm", container)
        return statistics.median(times)

    def refuses_missing_settings(self, name: str, entry: dict) -> None:
        """Starts the service without one setting at a time. It must end by itself, and not with code 0."""
        settings = self.environment(entry, "seed", name)
        for missing in settings:
            container = f"{self.id}-{name}-without"
            rest = {key: value for key, value in settings.items() if key != missing}
            docker("run", "-d", "--name", container, "--label", f"bench={self.id}", "--network", self.id,
                   "-v", f"{self.id}:/run/bench:ro", *flags(rest), f"jumper-bench/{name}")
            for _ in range(100):
                running, code = docker("inspect", "-f", "{{.State.Running}} {{.State.ExitCode}}", container).split()
                if running == "false":
                    break
                time.sleep(0.05)
            if running == "true" or code == "0":
                raise SystemExit(f"{name} starts without {missing}, or ends with code 0:\n{logs(container)}")
            docker("rm", "-f", container)
        print(f"  {name}: refuses to start without any of {len(settings)} settings", flush=True)

    @contextlib.contextmanager
    def service(self, name: str, entry: dict):
        """Starts a service beside its own fresh database, and gives its name, its process and the time to its first answer.

        A holder keeps the network address, as in a Kubernetes pod. So the prober finds a closed port before the start, and
        never waits for a name or an address.
        """
        self.databases += 1
        database = f"fruits_{uuid.uuid4().hex[:12]}"
        docker("exec", f"{self.id}-database", "psql", "-qU", "fruits", "-d", "postgres", "-c",
               f"CREATE DATABASE {database} TEMPLATE seed")
        host, label = f"{name}-{self.databases}", f"{name}-{self.id}"
        self.container(f"{host}-pod", "--network", self.id, "--network-alias", host, TOOLS, "sleep", "infinity")
        environment = self.environment(entry, database, label)
        limits = [] if entry.get("judge_only") else self.limits()
        container = f"{self.id}-{host}"
        docker("create", "--name", container, "--label", f"bench={self.id}", "--network", f"container:{container}-pod",
               "-v", f"{self.id}:/run/bench:ro", *limits, *flags(environment),
               f"jumper-bench/{name}")
        prober = subprocess.Popen(["docker", "exec", f"{self.id}-tools", "python", "/probe.py", "first_answer",
                                   json.dumps({"host": host, "port": PORT, "path": "/fruits", "seconds": 25})],
                                  stdout=subprocess.PIPE, encoding="utf-8")
        prober.stdout.readline()  # It asks already.
        docker("start", container)
        answer = json.loads(prober.communicate()[0].splitlines()[-1])
        if "error" in answer:
            raise SystemExit(f"{name} gave no good answer, only {answer['error']}:\n" + logs(container))
        process, started = docker("inspect", "-f", "{{.State.Pid}} {{.State.StartedAt}}", container).split()
        try:
            yield {"host": host, "label": label, "container": container, "process": int(process),
                   "first_answer_ms": answer["answered_ns"] / 1e6 - milliseconds(started)}
        finally:
            begin = time.monotonic()
            docker("stop", "-t", "15", container)
            self.last_stop = {"exit_code": int(docker("inspect", "-f", "{{.State.ExitCode}}", container)),
                              "seconds": round(time.monotonic() - begin, 2)}
            docker("rm", "-fv", container, f"{container}-pod")
            docker("exec", f"{self.id}-database", "psql", "-qU", "fruits", "-d", "postgres", "-c",
                   f"DROP DATABASE {database} WITH (FORCE)")

    def test(self, name: str, entry: dict) -> str:
        """Runs the acceptance tests, then the short ones while the database hangs, then asks whether the service recovers."""
        if not entry.get("judge_only"):
            self.refuses_missing_settings(name, entry)
        with self.service(name, entry) as service:
            command = ["docker", "exec", f"{self.id}-tools", "python", "/tests/acceptance.py", f"http://{service['host']}:{PORT}",
                       "--traces", "/run/bench/traces.jsonl", "--service-name", service["label"],
                       "--private-key", "/run/bench/private.pem", "--issuer", self.issuer, "--audience", self.audience,
                       *entry.get("tests", [])]
            docker("exec", f"{self.id}-tools", "sh", "-c", ": > /run/bench/traces.jsonl")
            for extra in ([], ["--database-down"]):
                if extra:
                    docker("pause", f"{self.id}-database")
                try:
                    done = subprocess.run([*command, *extra], capture_output=True, encoding="utf-8", errors="replace")
                finally:
                    if extra:
                        docker("unpause", f"{self.id}-database")
                if done.returncode:
                    raise SystemExit(f"{name} fails the acceptance tests:\n{done.stdout[-6000:]}{done.stderr[-3000:]}\n"
                                     + logs(service["container"]))
                summary = (done.stdout.strip().splitlines() or ["no output"])[-1]
                print(f"  {name}: {summary}", flush=True)
            self.probe("first_answer", host=service["host"], port=PORT, path="/fruits", seconds=15)
        return "passed"

    def measure(self, name: str, entry: dict, plan: dict) -> dict:
        docker("exec", f"{self.id}-tools", "sh", "-c", ": > /run/bench/traces.jsonl")
        with self.service(name, entry) as service:
            run = self.probe("run", host=service["host"], port=PORT, process=service["process"],
                             issuer=self.issuer, audience=self.audience,
                             idle=plan["idle_seconds"], warm=plan["warm_seconds"], load=plan["load_seconds"], rate=self.arguments.rate)
            output = subprocess.run(["docker", "logs", service["container"]], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            run["log_lines"] = output.stdout.count(b"\n")
            time.sleep(6)  # Spans leave every 5 seconds, and userver loses the ones that still wait when it stops.
        time.sleep(1)  # Axum sends its last spans when it stops. The collector writes them within 200 ms.
        sent = self.arguments.rate * (plan["warm_seconds"] + plan["load_seconds"])
        run["sampled_part"] = self.probe("server_spans") / sent
        return {"first_answer_ms": service["first_answer_ms"], **run, "stop": self.last_stop}


def milliseconds(moment: str) -> float:
    """Docker writes nine decimals, which datetime cuts to six."""
    whole, _, rest = moment.rstrip("Z").partition(".")
    seconds = datetime.datetime.fromisoformat(whole).replace(tzinfo=datetime.timezone.utc).timestamp()
    return seconds * 1000 + float(f"0.{rest or 0}") * 1000


def machine(cgroup: int, cpus: dict) -> dict:
    info = json.loads(docker("info", "--format", "{{json .}}"))
    model = docker("run", "--rm", TOOLS, "sh", "-c", "grep -m1 'model name' /proc/cpuinfo || uname -m")
    return {"processor": model.partition(":")[2].strip() or model, "threads": info["NCPU"], "memory_bytes": info["MemTotal"],
            "kernel": info["KernelVersion"], "system": info["OperatingSystem"], "docker": info["ServerVersion"],
            "cgroup_version": cgroup, "host": platform.system(), "cpus_of": cpus}


def git(*arguments: str) -> str:
    return subprocess.run(["git", *arguments], cwd=BENCH, capture_output=True, encoding="utf-8").stdout.strip()


def summary(runs: list[dict]) -> dict:
    result = {}
    for name, unit, value in METRICS:
        values = [value(run) for run in runs]
        result[name] = {"unit": unit, "median": round(statistics.median(values), 3), "min": round(min(values), 3),
                        "max": round(max(values), 3)}
    return result


def show(services: dict) -> None:
    names = [name for name in services if "summary" in services[name]]
    if not names:
        return
    print(f"\n{'median (min to max)':<30}" + "".join(f"{name:>32}" for name in names))
    for metric, unit, _ in METRICS:
        cells = (services[name]["summary"][metric] for name in names)
        print(f"{f'{metric}, {unit}':<30}" + "".join(f"{f'''{c['median']:.2f} ({c['min']:.2f} to {c['max']:.2f})''':>32}" for c in cells))
    for key in ("packed_bytes", "unpacked_bytes"):
        print(f"{f'image, {key[:-6]}, MB':<30}" + "".join(f"{services[name]['image'][key] / 1e6:>32.1f}" for name in names))


def problems(name: str, runs: list) -> list:
    bad = [f"{name}: {run['requests'] - run['good']} of {run['requests']} requests failed, {run['status_codes']}"
           for run in runs if run["good"] != run["requests"]]
    bad += [f"{name}: {run['warm_up_failed']} requests failed in the warm-up" for run in runs if run["warm_up_failed"]]
    bad += [f"{name}: {run['log_lines']} lines in the log, so it logs requests" for run in runs if run["log_lines"] > 200]
    bad += [f"{name}: only {run['sampled_part']:.1%} of the requests left a span, and 10% should" for run in runs if run["sampled_part"] < 0.08]
    bad += [f"{name}: ended with code {run['stop']['exit_code']}" for run in runs if run["stop"]["exit_code"]]
    return bad


def main() -> int:
    known = json.loads((BENCH / "services.json").read_text(encoding="utf-8"))
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--services", nargs="+", choices=known, metavar="NAME")
    parser.add_argument("--full", action="store_true")
    parser.add_argument("--repeats", type=int)
    parser.add_argument("--rate", type=int, default=1000, help="requests per second, sent whether answers come or not")
    parser.add_argument("--cpus", type=int, default=1)
    parser.add_argument("--memory", type=int, default=128, help="the limit in MiB")
    parser.add_argument("--pool", type=int, default=10)
    parser.add_argument("--no-build", action="store_true")
    parser.add_argument("--tests-only", action="store_true")
    parser.add_argument("--skip-tests", action="store_true", help="only to try the script. The result says so")
    arguments = parser.parse_args()
    chosen = arguments.services or [name for name, entry in known.items() if not entry.get("judge_only")]
    plan = dict(FULL if arguments.full else QUICK)
    plan["repeats"] = arguments.repeats or plan["repeats"]
    # Read before the build, because somebody can commit during a long run.
    source = {"commit": git("rev-parse", "HEAD"), "changed_files": git("status", "--porcelain").splitlines(), "built": not arguments.no_build}

    if not arguments.no_build:
        build(BENCH / "tools", TOOLS)
        for name in chosen:
            build(BENCH / known[name]["folder"], f"jumper-bench/{name}")

    services = {name: {"tests": "skipped", "pins": pins(BENCH / known[name]["folder"]), "runs": []} for name in chosen}
    with Bench(arguments) as bench:
        for name in chosen:
            if not arguments.skip_tests:
                services[name]["tests"] = bench.test(name, known[name])
        if arguments.tests_only:
            return 0
        measured = [name for name in chosen if not known[name].get("judge_only")]
        if not measured:
            raise SystemExit("Nothing to measure: these services only take --tests-only")
        container_start = bench.container_start()
        start = time.monotonic()
        for number in range(plan["repeats"]):
            for name in measured if number % 2 == 0 else reversed(measured):  # The order changes, so that none is always first.
                run = bench.measure(name, known[name], plan)
                services[name]["runs"].append(run)
                print(f"  {name} {number + 1}/{plan['repeats']}: {run['memory_peak_bytes'] / MIB:.1f} MiB, "
                      f"{run['cpu_us_per_request']:.0f} us, first answer {run['first_answer_ms']:.0f} ms", flush=True)
        seconds = time.monotonic() - start
        cpus = bench.cpus

    bad = []
    for name in measured:
        runs = services[name]["runs"]
        services[name] |= {"image": {"id": docker("inspect", "-f", "{{.Id}}", f"jumper-bench/{name}"), **image_size(f"jumper-bench/{name}")},
                           "summary": summary(runs)}
        bad += problems(name, runs)
    result = {
        "when": datetime.datetime.now(datetime.timezone.utc).isoformat(timespec="seconds"),
        **source,
        "warning": "Figures from a cloud or shared machine prove only that this script works. They are not the result.",
        "machine": machine(services[measured[0]]["runs"][0]["cgroup_version"], cpus),
        "limits": {"cpus": arguments.cpus, "memory_mib": arguments.memory, "pool": arguments.pool},
        "load": {"requests_per_second": arguments.rate, "mix": "70% one fruit, 20% all fruits, 10% replace prices", **plan},
        "versions": {"postgres": POSTGRES, "collector": COLLECTOR, "tools": pins(BENCH / "tools")},
        "container_start_ms": round(container_start, 1), "measuring_seconds": round(seconds, 1), "problems": bad, "services": services,
    }
    folder = BENCH / "results"
    folder.mkdir(exist_ok=True)
    file = folder / f"{result['when'].replace(':', '').replace('+0000', 'Z')}.json"
    file.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    show(services)
    print(f"first_answer holds about {container_start:.0f} ms in which Docker sets up the container, before any program runs.")
    print(f"\n{result['warning']}\nmeasured for {seconds:.0f} s, written to {file}")
    for line in bad:
        print("PROBLEM", line)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
