"""Records what the Spring original of timewarp answers to a fixed list of requests.

    python tests/acceptance/record.py --source <timewarp folder>           record, and write the files
    python tests/acceptance/record.py --source <timewarp folder> --check   record, and compare with the files

Each run starts two fresh copies of the original per mode, each with an empty database, and the two must agree.
The original is built from the commit named in timewarp/requests.json, so nothing in its folder changes.
Needs Docker, Git and Python 3.9 or newer. README.md in this folder explains the files.
"""
import argparse
import base64
import concurrent.futures
import http.client
import json
import os
import pathlib
import re
import subprocess
import sys
import time

HERE = pathlib.Path(__file__).resolve().parent / "timewarp"
SPEC = json.loads((HERE / "requests.json").read_text(encoding="utf-8"))
START_LIMIT_SECONDS = 120


def run(*command, **options):
    done = subprocess.run(command, capture_output=True, **options)
    if done.returncode:
        raise RuntimeError(f"{' '.join(command[:4])} failed:\n{(done.stdout + done.stderr).decode(errors='replace')}")
    return done.stdout.decode().strip()


def build(source):
    commit = SPEC["original"]["commit"]
    image = f"jumper-original-timewarp:{commit[:7]}"
    files = subprocess.run(["git", "-C", source, "archive", commit], capture_output=True)
    if files.returncode:
        raise RuntimeError(f"{source} has no commit {commit}:\n{files.stderr.decode(errors='replace')}")
    run("docker", "build", "-q", "-t", image, "-", input=files.stdout)
    # The author's Dockerfile names its Java image by a tag that moves.
    java = subprocess.run(["docker", "run", "--rm", "--entrypoint", "java", image, "-version"], capture_output=True)
    if SPEC["original"]["java"] not in java.stderr.decode():
        print(f"Note: the stored answers came from another Java. This run uses:\n{java.stderr.decode()}")
    return image


def wait(what, ready):
    end = time.monotonic() + START_LIMIT_SECONDS
    while time.monotonic() < end:
        if ready():
            return
        time.sleep(0.5)
    raise RuntimeError(f"{what} was not ready after {START_LIMIT_SECONDS} seconds")


class Original:
    """One copy of the original with its own network and its own empty database."""

    def __init__(self, image, name, settings):
        self.image, self.settings = image, settings
        self.net, self.db, self.app = name, f"{name}-db", f"{name}-app"

    def __enter__(self):
        try:
            self.start()
            return self
        except BaseException:
            self.__exit__()
            raise

    def start(self):
        run("docker", "network", "create", self.net)
        run("docker", "run", "-d", "--name", self.db, "--network", self.net, "--tmpfs", "/var/lib/postgresql/data",
            "-e", "POSTGRES_DB=timewarp", "-e", "POSTGRES_USER=timewarp", "-e", "POSTGRES_PASSWORD=timewarp",
            SPEC["original"]["database"])
        # "-h localhost" matters: the server that only prepares the database does not listen on TCP.
        wait("The database", lambda: subprocess.run(
            ["docker", "exec", self.db, "pg_isready", "-q", "-h", "localhost", "-U", "timewarp"],
            capture_output=True).returncode == 0)
        settings = {"SPRING_DATASOURCE_URL": f"jdbc:postgresql://{self.db}:5432/timewarp", **self.settings}
        run("docker", "run", "-d", "--name", self.app, "--network", self.net, "-p", "127.0.0.1::8080",
            *[part for key, value in settings.items() for part in ("-e", f"{key}={value}")], self.image)
        self.address = run("docker", "port", self.app, "8080/tcp").splitlines()[0]
        wait("The original", self.is_ready)
        run("docker", "exec", "-i", self.db, "psql", "-q", "-U", "timewarp", "-d", "timewarp", "-v", "ON_ERROR_STOP=1",
            input=SPEC["prepare"].encode())

    def is_ready(self):
        if run("docker", "inspect", "-f", "{{.State.Running}}", self.app) != "true":
            logs = subprocess.run(["docker", "logs", "--tail", "20", self.app], capture_output=True)
            text = (logs.stdout + logs.stderr).decode(errors="replace")
            raise RuntimeError("The original stopped. The start of its last log lines:\n"
                               + "\n".join(line[:1000] for line in text.splitlines()[-3:]))
        try:
            return send(self.address, {"method": "GET", "path": "/actuator/health/readiness"})["status"] == 200
        except (OSError, http.client.HTTPException):
            return False

    def __exit__(self, *_):
        subprocess.run(["docker", "rm", "-f", "-v", self.app, self.db], capture_output=True)
        subprocess.run(["docker", "network", "rm", self.net], capture_output=True)
        left = subprocess.run(["docker", "ps", "-aq", "--filter", f"name={self.net}"], capture_output=True)
        if left.returncode or left.stdout:
            print(f"Warning: containers named {self.net}-* may still run. README.md shows how to remove them.")


def send(address, request):
    if "json" in request:
        body = json.dumps(request["json"], ensure_ascii=False, separators=(",", ":")).encode()
    elif "base64" in request:
        body = base64.b64decode(request["base64"])
    elif "nested_arrays" in request:
        body = b"[" * request["nested_arrays"] + b"]" * request["nested_arrays"]
    else:
        body = request["text"].encode() if "text" in request else None
    # A fixed Host, because the real port differs in each run.
    headers = {"Host": "localhost", **request.get("headers", {})}
    if "long_header" in request:
        name, length = request["long_header"]
        headers[name] = "x" * length
    connection = http.client.HTTPConnection(address, timeout=10)
    try:
        connection.request(request["method"], request["path"], body=body, headers=headers)
        answer = connection.getresponse()
        text = answer.read().decode("utf-8")
        return {"status": answer.status, "headers": [list(pair) for pair in answer.getheaders()], "body": text}
    finally:
        connection.close()


def mask(answer):
    """Replaces the values that differ in each run. Only a value of the expected form is replaced."""
    for rule in SPEC["changing"]:
        if "header" in rule:
            for pair in answer["headers"]:
                if pair[0].lower() == rule["header"].lower() and re.fullmatch(rule["form"], pair[1]):
                    pair[1] = rule["name"]
        else:
            around = re.escape(rule["before"]), re.escape(rule["after"])
            answer["body"] = re.sub(f"({around[0]})(?:{rule['form']})({around[1]})", rf"\g<1>{rule['name']}\g<2>",
                                    answer["body"])
    return answer


def ask_all(address, database, send=send):
    """Sends every request in order. The last ones need a lost database, so it stops the container named here."""
    answers, stopped = {}, False
    for case in SPEC["cases"]:
        if case.get("database") == "stopped" and not stopped:
            run("docker", "stop", "-t", "5", database)
            stopped = True
        answers[case["id"]] = mask(send(address, case))
    return answers


def record(image, mode, copy, extra=None):
    settings = {**SPEC["modes"][mode]["settings"], **(extra or {})}
    with Original(image, f"jumper-record-{os.getpid()}-{mode}-{copy}", settings) as original:
        return ask_all(original.address, original.db)


def differences(first, second):
    """Lists each case that differs, with the contracts it belongs to."""
    contracts = {case["id"]: ", ".join(case["contracts"]) or "no contract" for case in SPEC["cases"]}
    found = []
    for case in dict.fromkeys([*first, *second]):
        one, two = first.get(case), second.get(case)
        if one != two:
            parts = [f"    {part}: {one[part]!r}\n    {' ' * len(part)}  {two[part]!r}"
                     for part in ("status", "headers", "body") if one[part] != two[part]] if one and two else \
                    ["    only one side has this case"]
            found.append(f"  {case} ({contracts.get(case, 'unknown case')})\n" + "\n".join(parts))
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--source", required=True, help="the folder that holds the timewarp repository")
    parser.add_argument("--check", action="store_true", help="compare with the stored files and write nothing")
    options = parser.parse_args()

    ids = [case["id"] for case in SPEC["cases"]]
    if len(ids) != len(set(ids)):
        raise RuntimeError("Two cases in requests.json have the same id")

    image = build(options.source)
    jobs = [(mode, copy) for mode in SPEC["modes"] for copy in (1, 2)]
    with concurrent.futures.ThreadPoolExecutor(len(jobs)) as pool:
        answers = dict(zip(jobs, pool.map(lambda job: record(image, *job), jobs)))

    failed = False
    for mode in SPEC["modes"]:
        unstable = differences(answers[mode, 1], answers[mode, 2])
        if unstable:
            print(f"{mode}: two runs of the original differ in {len(unstable)} cases\n" + "\n".join(unstable))
            failed = True
    if failed:
        return 1  # Nothing is written, so the stored files stay a pair.

    for mode in SPEC["modes"]:
        path = HERE / "answers" / f"{mode}.json"
        if not options.check:
            path.parent.mkdir(exist_ok=True)
            path.write_text(json.dumps(answers[mode, 1], ensure_ascii=False, indent=1) + "\n", encoding="utf-8",
                            newline="\n")
            print(f"{mode}: {len(ids)} answers recorded, equal in two runs")
            continue
        found = differences(json.loads(path.read_text(encoding="utf-8")), answers[mode, 1])
        if found:
            print(f"{mode}: {len(found)} cases differ from the stored answers (stored first)\n" + "\n".join(found))
            failed = True
        else:
            print(f"{mode}: {len(ids)} answers equal the stored ones")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    try:
        sys.exit(main())
    except RuntimeError as error:
        sys.exit(f"record: {error}")
