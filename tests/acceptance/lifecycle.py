"""Starts a probe program with chosen files, variables and arguments, watches it, stops it, and compares by contract.

    python tests/acceptance/lifecycle.py --program "<command>" --kind <kind> --metadata <file>    judge a program
    python tests/acceptance/lifecycle.py --reference            the Spring reference must give the stored answers
    python tests/acceptance/lifecycle.py --reference --record   store its answers. Two runs must agree
    python tests/acceptance/lifecycle.py --reference --prove    every scenario must report its planted faults

probe/PROBE.md says what a probe program does. --reference builds probe/reference and runs this script in its
container, so it needs only Docker and Python 3.9 or newer.
"""
import concurrent.futures
import http.client
import json
import pathlib
import re
import sys
import time

from harness import Judge, ended_badly


# Steps. Each returns what a person outside the program can see.

def settings(program, scenario, options):
    program.ready()
    return json.loads(program.ask("GET", "/settings")[1])


def greeting(program, scenario, options):
    program.ready()
    return program.ask("GET", "/greeting")[1]


def requests(program, scenario, options):
    program.ready()
    answers = []
    for method, path, *body in scenario["requests"]:
        status, text = program.ask(method, path, *body)
        answers.append({"request": " ".join([method, path, *map(json.dumps, body)]), "status": status,
                        "handler": text if status == 200 else None})
    return answers


def readiness(program, scenario, options):
    program.ready()
    time.sleep(0.2)  # The line was written before the answer, but it travels through another pipe.
    return {"startup task finished first": "startup task finished" in program.journal()}


def stop(program, scenario, options):
    program.ready()
    program.ask_to_stop()
    code = program.ended()
    return {"exit code": code, "journal": program.journal()}


def stop_during_request(program, scenario, options):
    program.ready()
    with concurrent.futures.ThreadPoolExecutor(1) as pool:
        running = pool.submit(program.ask, "GET", "/slow")
        program.wait("in the request", lambda: "request started" in program.journal())
        program.ask_to_stop()
        time.sleep(0.5)
        during = program.status()
        try:
            answer = list(running.result())
        except (OSError, http.client.HTTPException) as error:
            answer = f"no answer: {type(error).__name__}"
    code = program.ended()
    return {"running request": answer, "new request": during, "exit code": code, "journal": program.journal()}


def event(program, scenario, options):
    """Publishes one event. The names and the order of the listeners do not count: no contract fixes the order."""
    program.ready()
    answer = list(program.ask("POST", scenario["publish"]))
    time.sleep(0.5)  # A listener that wrongly runs later, on a thread that nobody waits for, needs time to write its line.
    program.ask_to_stop()
    code = program.ended()
    lines = [line for line in program.journal() if line.startswith(("listener ", "publish "))]
    ends = [n for n, line in enumerate(lines) if line.startswith("publish ")]
    calls = [(n, line) for n, line in enumerate(lines) if line.startswith("listener ")]
    return {"answer": answer, "exit code": code, "publisher": [lines[n] for n in ends], "calls": len(calls),
            "different listeners": len({line.split()[1] for _, line in calls}),
            "calls after the publisher went on": sum(n > min(ends, default=len(lines)) for n, _ in calls),
            "calls on another thread": sum(not line.endswith(" ran on the publisher's thread") for _, line in calls)}


def fails(program, scenario, options):
    code = ended_badly(program)
    if code is None:
        return "the program started"
    text = "\n".join(program.output)
    answer = {"exit code is zero": code == 0, "said ready": "ready" in program.journal()}
    if scenario.get("journal"):
        answer["journal"] = program.journal()
    if "named" in scenario:
        answer["named in the report"] = [name for name in scenario["named"] if name in text]
    if "path" in scenario:
        names = re.findall(r"(?i)\b(" + "|".join(scenario["path"]) + r")\b", text)
        chain = [name.lower() for n, name in enumerate(names) if n == 0 or names[n - 1].lower() != name.lower()]
        length = len(scenario["path"])
        rounds = [scenario["path"][n:] + scenario["path"][:n] for n in range(length)]  # A cycle has no first component.
        answer["whole path in the report"] = any(chain[n:n + length] in rounds for n in range(len(chain)))
    return answer


def metadata(program, scenario, options):
    return METADATA[options.kind](json.loads(pathlib.Path(options.metadata).read_text(encoding="utf-8")))


def conditions(program, scenario, options):
    program.ready()
    return CONDITIONS[options.kind](program)


STEPS = {"settings": settings, "greeting": greeting, "requests": requests, "readiness": readiness, "stop": stop,
         "stop-during-request": stop_during_request, "event": event, "fails": fails, "metadata": metadata, "conditions": conditions}


# Two documents have their own form in each framework. A reader per kind of program turns them into one form.

def spring_metadata(document):
    kinds = {"java.lang.Integer": "integer", "java.lang.Boolean": "true or false",
             "java.time.Duration": "duration", "java.lang.String": "text",
             "java.util.List<java.lang.String>": "list of text", "java.util.List<java.time.Duration>": "list of duration",
             "java.util.List<org.springframework.util.unit.DataSize>": "list of size"}
    return {entry["name"]: {"type": kinds.get(entry["type"], entry["type"]),
                            "default": None if entry.get("defaultValue") == "" else entry.get("defaultValue"),
                            "description": entry.get("description")} for entry in document["properties"]}


def spring_conditions(program):
    contexts = json.loads(program.ask("GET", "/actuator/conditions")[1])["contexts"]
    report = next(iter(contexts.values()))
    starters = {}
    for starter in ("Greeting", "Ledger"):
        refused = [entry for name, entry in report["negativeMatches"].items() if name.startswith(starter + "AutoConfiguration")]
        accepted = [entry for name, entry in report["positiveMatches"].items() if name.startswith(starter + "AutoConfiguration")]
        reasons = json.dumps(refused or accepted)
        if refused or accepted:
            starters[starter.lower()] = {"active": not refused, "has a reason": '"message"' in reasons, "the reason names": [
                name for name in ("probe.ledger.enabled", "ownGreeter") if name in reasons]}
    return starters


METADATA = {"spring": spring_metadata}
CONDITIONS = {"spring": spring_conditions}


class Lifecycle(Judge):
    def spoil(self, fault, answer):
        if fault == "CFG-10":  # The reference cannot change its own file.
            for entry in answer["metadata"].values():
                entry["description"] = None


if __name__ == "__main__":
    sys.exit(Lifecycle(
        __file__, "probe", STEPS, needs_metadata=True,
        reference_program="java -XX:TieredStopAtLevel=1 -XX:AOTCache=/probe/probe.aot -jar /probe/app/probe.jar",
        reference_options=["--metadata", "/probe/spring-configuration-metadata.json"]).main())
