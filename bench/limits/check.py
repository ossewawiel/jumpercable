#!/usr/bin/env python3
"""The check of WEB-12: many large bodies at the same moment do not end a service in a container of 128 MiB.

    python bench/limits/check.py                       builds, sends each load three times, and ends with 1 when a service ended
    python bench/limits/check.py --source FOLDER       the same programs with the libraries of another state of this repository
    python bench/limits/check.py --many                the loads of many small bodies with a full list (D-87, section 6, point 1)

It needs Python 3.11 and Docker. Each load gets a new container with 1 CPU, 128 MiB and no swap, as bench/measure.py starts it.
After the load the service must still run and answer the next request. At least one body must have got another answer than 503, and
a body that did not fit must have got 503 with `retry-after`. The loads of --many are a measurement: they fail nothing, because D-87 knows that they can end a service.
"""
import argparse
import json
import pathlib
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import measure  # noqa: E402

MB = 1_000_000
LOADS = [  # The service, its path, how many bodies, the bytes of each, and what is in them.
    ("fruits", "/fruits", 25, MB, "name"),
    ("fruits", "/fruits", 40, MB, "name"),
    ("fruits", "/fruits", 60, MB, "name"),
    ("fruits", "/fruits", 200, MB // 10, "name"),
    ("lists", "/plain", 40, MB, "list"),
    ("lists", "/awaits", 40, MB, "list"),
]
MANY = [  # 10,000 items in 30 kB: as many as the default allows.
    ("lists", "/plain", 400, 30_000, "list"),
    ("lists-20-threads", "/plain", 400, 30_000, "list"),
    ("lists", "/awaits", 100, 30_000, "list"),
    ("lists", "/awaits", 400, 30_000, "list"),
]
ENTRIES = {
    "fruits": {"environment": {"OTEL_EXPORTER_OTLP_ENDPOINT": "http://collector:4318"}},
    "lists": {"environment": {"SERVER_PORT": "{port}", "LOGGING_LEVEL_ROOT": "warn"}},
    "lists-20-threads": {"environment": {"SERVER_PORT": "{port}", "LOGGING_LEVEL_ROOT": "warn", "JUMPER_ASYNC_PLAIN_THREADS": "20", "JUMPER_ASYNC_PLAIN_QUEUE": "1000"}},
}


def build(source: pathlib.Path) -> None:
    measure.build(measure.BENCH / "tools", measure.TOOLS)
    measure.build(source, "jumper-bench/limits-fruits")
    print("building jumper-bench/limits-lists", flush=True)
    done = subprocess.run(["docker", "build", "-t", "jumper-bench/limits-lists", "-f", str(HERE / "Dockerfile"), "--build-context", f"program={HERE}", str(source)],
                          capture_output=True, encoding="utf-8", errors="replace")
    if done.returncode:
        raise SystemExit(done.stdout[-4000:] + done.stderr[-4000:])


def peak(bench: measure.Bench, process: int) -> float | None:
    """The most memory that the process itself has held, in MiB. None: it has ended."""
    text = measure.docker("exec", f"{bench.id}-tools", "cat", f"/proc/{process}/status", check=False)
    for line in text.splitlines():
        if line.startswith("VmHWM:"):
            return int(line.split()[1]) / 1024
    return None


def verdict(answers: dict, running: bool, answers_next: bool, out_of_memory: bool) -> str:
    """`lives`, or what is wrong. `answers` counts the bodies by what came back, as send.py prints it."""
    if not running:
        return "ENDED, out of memory" if out_of_memory else "ENDED"
    if not answers_next or "no answer" in answers or "503" in answers:
        return "LIVES, WITH A WRONG ANSWER"
    if all(answer.startswith("503") for answer in answers):  # A server that refuses everybody lives too, and is of no use.
        return "LIVES, AND TOOK NO BODY"
    return "lives"


def run(bench: measure.Bench, load: tuple) -> tuple[bool, str]:
    name, path, count, size, kind = load
    entry = ENTRIES[name]
    entry = {"environment": {key: value.replace("{port}", str(measure.PORT)) for key, value in entry["environment"].items()}}
    with bench.service("limits-fruits" if name == "fruits" else "limits-lists", entry) as service:
        sent = subprocess.run(["docker", "exec", "-i", f"{bench.id}-tools", "python", "-", service["host"], str(measure.PORT), path, str(count), str(size), kind],
                              input=(HERE / "send.py").read_text(encoding="utf-8"), capture_output=True, encoding="utf-8")
        if sent.returncode:
            raise SystemExit(sent.stderr[-3000:])
        answers = json.loads(sent.stdout)
        try:
            bench.probe("first_answer", host=service["host"], port=measure.PORT, path="/fruits", seconds=10)
            answers_next = True
        except SystemExit:
            answers_next = False
        most = peak(bench, service["process"])
        running, killed = measure.docker("inspect", "-f", "{{.State.Running}} {{.State.OOMKilled}}", service["container"]).split()
        log = subprocess.run(["docker", "logs", service["container"]], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, encoding="utf-8", errors="replace").stdout
        warned = sum("JUMPER-HTTP-0005" in line for line in log.splitlines())
    end = verdict(answers, running == "true", answers_next, killed == "true")
    return end == "lives", f"{end}{f', at most {most:.0f} MiB' if most else ''}, answers {answers}, {warned} lines JUMPER-HTTP-0005"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--source", type=pathlib.Path, default=HERE.parent.parent)
    parser.add_argument("--many", action="store_true")
    parser.add_argument("--repeats", type=int, default=3)
    parser.add_argument("--no-build", action="store_true")
    arguments = parser.parse_args()
    if not arguments.no_build:
        build(arguments.source.resolve())
    bad = 0
    with measure.Bench(argparse.Namespace(cpus=1, memory=128, pool=10, rate=0)) as bench:
        for load in MANY if arguments.many else LOADS:
            name, path, count, size, kind = load
            for _ in range(arguments.repeats):
                lives, said = run(bench, load)
                bad += not lives
                print(f"{name} POST {path}, {count} bodies of {size // 1000} kB with a {kind}: {said}", flush=True)
    if arguments.many:
        return 0
    print(f"{bad} of {len(LOADS) * arguments.repeats} loads ended the service or got a wrong answer" if bad else "every load was survived")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
