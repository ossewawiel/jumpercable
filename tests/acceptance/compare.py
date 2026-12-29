"""Sends the same requests to the Spring original of timewarp and to a candidate, and reports by contract.

    python tests/acceptance/compare.py <original> <candidate> --databases <container> <container>
    python tests/acceptance/compare.py stored <candidate> --databases <container>
    python tests/acceptance/compare.py --prove <timewarp folder>

An address looks like 127.0.0.1:8080. "stored" uses the recorded answers, so the original need not run.
README.md says how to start both programs. The last requests need a lost database, so the script stops each database
container named here.
--same-program compares two copies of the original, without the rules that are stricter than Spring.
--prove starts copies of the original and shows that this script accepts an equal copy and reports planted faults.
"""
import argparse
import collections
import concurrent.futures
import http
import http.client
import json
import posixpath
import re
import subprocess
import sys
import unittest

import harness
import record
from record import SPEC

MODE = "problem-details"  # D-36
PROBLEM = "application/problem+json"
IGNORED = {name.lower() for name in SPEC["not_compared"]["headers"]}
FORMAT = {"content-type", "content-language"}
CORRELATION = "x-correlation-id"
LISTS = {"accept", "allow"}  # The order inside these headers has no meaning.
INSIDE = re.compile(  # A path, a source file, a C++, dotted or exception type name, a host with its port, SQL
    r"[/\\]\w+[/\\]|\.(?:c|cc|cpp|cppm|cxx|h|hpp|hxx|ixx|java)\b|::|\w+\.\w+\.\w+|[a-z][\w-]*:\d+"
    r"|\bselect\b.+\bfrom\b|\binsert into\b|\bupdate\b.+\bset\b|\bdelete from\b"
    r"|\b(?:relation|constraint|column|table|byte sequence for encoding) \"|\bsqlstate\b|\w+exception\b", re.IGNORECASE)
VERSION = re.compile(r"(?<=[\w-]/)\d+(?:\.\d+){0,2}(?![\w./\\])")  # In Server: name/1.2.3. An address has a fourth number.


def headers(answer):
    """The headers that count, as {name: value}. A header that is sent twice keeps both values."""
    kept = {}
    for name, value in answer["headers"]:
        name = name.lower()
        if name in LISTS:
            value = ", ".join(sorted(part.strip() for part in value.split(",")))
        if name not in IGNORED:
            kept[name] = f"{kept[name]} | {value}" if name in kept else value
    return kept


def parsed(answer):
    try:
        return json.loads(answer["body"])
    except (ValueError, RecursionError):
        return None


def problem_fault(case, answer):
    """Where WEB-05 is stricter than Spring, only the standard text may be sent, so nothing can leak."""
    body = parsed(answer)
    if not isinstance(body, dict):
        return "it is not a problem document"
    status = answer["status"]
    title = http.HTTPStatus(status).phrase if status in list(http.HTTPStatus) else None
    allowed = {"status": [status], "title": [title], "detail": [None, title], "type": [None, "about:blank"],
               "instance": [None, case["path"].split("?")[0]]}
    for name, values in allowed.items():
        if body.get(name) not in values:
            return f"{name} is {body.get(name)!r}, allowed: {values}"
    extra = set(body) - set(allowed)
    return f"it has the members {sorted(extra)}" if extra else None


def inside(case, words):
    """Finds what tells the caller about the inside of the program."""
    asked = case["path"].split("?")[0]  # A port may repeat what the caller asked for, also in its shortest form.
    for path in (asked.strip("/"), posixpath.normpath(asked.replace("//", "/")).strip("/")):
        words = words.replace(path, "") if path else words
    return INSIDE.search(words)


def header_leak(case, answer, name, value):
    """WEB-05 is about errors, so a header of a successful answer is not searched."""
    if value is None or answer["status"] < 400:
        return None
    return inside(case, VERSION.sub("", value) if name == "server" else value)


def body_fault(case, one, two):
    if one["body"] == two["body"]:
        return None
    different = f"expected  {one['body']!r}\n    candidate {two['body']!r}"
    is_problem = headers(one).get("content-type") == PROBLEM
    # timewarp fixes the order of its members and writes 8.0, so its own bodies must be equal as text.
    if not is_problem and not case["path"].startswith("/actuator"):
        return different
    first, second = parsed(one), parsed(two)
    if is_problem and isinstance(second, dict) and case["id"] not in SPEC["wording"]["timewarp_wrote"]:
        words = second.get("detail")
        if not isinstance(words, str) or not words:
            return "detail is missing"
        leak = inside(case, words)
        if leak and words != first["detail"]:
            return f"detail tells the caller about the inside of the program: {leak.group()!r}"
        first, second = {**first, "detail": ""}, {**second, "detail": ""}
    return None if first == second else different


def differences(case, one, two, strict=False):
    """The contracts to blame, and the faults: each is a part of the answer and a text."""
    name, contracts = case["id"], case["contracts"] or ["timewarp"]
    want, have = headers(one), headers(two)
    if strict:
        want["content-type"] = PROBLEM
        want.pop("content-language", None)
        if "allow" in want:
            want["allow"] = SPEC["stricter"]["allow"].get(name, want["allow"])
        if CORRELATION not in want and not header_leak(case, two, CORRELATION, have.get(CORRELATION)):
            have.pop(CORRELATION, None)  # Spring's server refused the request before timewarp saw it.
    behaviour, form, faults, blamed = contracts, contracts, [], set()
    if "WEB-05" in contracts or want.get("content-type") == PROBLEM:  # A stricter answer can be an error where Spring's is none.
        behaviour, form = [other for other in contracts if other != "WEB-05"] or contracts, ["WEB-05"]

    def fault(part, text, guilty):
        faults.append((part, text))
        blamed.update(guilty)

    if one["status"] != two["status"]:
        fault("status", f"original  {one['status']}\n    candidate {two['status']}", behaviour)
    for header in sorted(set(want) | set(have)):
        if want.get(header) == have.get(header):
            continue
        leak = header_leak(case, two, header, have.get(header))
        if leak:
            fault(header, f"tells the caller about the inside of the program: {leak.group()!r}", ["WEB-05"])
        if not (header in FORMAT and one["status"] != two["status"]):
            extra = header not in want and header != "allow"  # Such as Server, from the port's HTTP library
            guilty = form if header in FORMAT else ["timewarp"] if extra or header == CORRELATION else behaviour
            if leak and guilty == ["timewarp"]:
                continue  # Already reported, against WEB-05
            fault(header, f"expected  {want.get(header)}\n    candidate {have.get(header)}", guilty)
    if one["status"] == two["status"]:  # Another status explains another format and body.
        text = problem_fault(case, two) if strict else body_fault(case, one, two)
        if text:
            fault("body", text, form)
    return sorted(blamed), faults


def stricter_answer(case, candidate):
    """The one other answer that is right for this case (D-66, section 4), in the form of a recorded one, or None."""
    accepted = SPEC["stricter_answers"]["cases"].get(case["id"])
    if not accepted or any(candidate[name]["status"] != status for name, status in accepted.get("after", {}).items()):
        return None
    return {"status": accepted["status"], "headers": list(accepted["headers"].items()),
            "body": json.dumps(accepted["body"], ensure_ascii=False, separators=(",", ":"))}


def compare(original, candidate, same_program=False):
    """Returns {case: (contracts, faults)} for each case that differs. A fault is a part of the answer and a text."""
    found = {}
    for case in SPEC["cases"]:
        name = case["id"]
        two = candidate[name]
        strict = name in SPEC["stricter"]["cases"] and not same_program
        contracts, faults = differences(case, original[name], two, strict)
        other = None if same_program else stricter_answer(case, candidate)
        if faults and other and other["status"] == two["status"]:
            # Each right answer is compared as a whole. When both differ, the report is about the nearer one.
            blamed, wrong = differences(case, other, two)
            if original[name]["status"] != two["status"] or len(wrong) <= len(faults):
                contracts, faults = blamed, wrong
        if faults:
            found[name] = contracts, faults
    return found


def report(found):
    total = collections.Counter(name for case in SPEC["cases"] for name in case["contracts"] or ["timewarp"])
    for contract, count in sorted(total.items()):
        wrong = [case for case, (contracts, _) in found.items() if contract in contracts]
        print(f"{contract:9}{count:3} cases, " + (f"{len(wrong)} DIFFER" if wrong else "equal"))
    same = collections.defaultdict(list)
    for case, (contracts, faults) in found.items():
        for fault in faults:
            same[fault].append(f"{case} ({', '.join(contracts)})")
    for (part, text), cases in same.items():
        print(f"\n{part}: {', '.join(cases)}\n    {text}")
    print("\nNot judged at all:")
    for contract, what in SPEC["not_judged"].items():
        print(f"  {contract}: {what}")
    # Blame helps to find the cause. A contract holds only if no case that names it went wrong, whoever is to blame.
    wrong = [case for case, (blamed, _) in found.items() if blamed != ["timewarp"]]
    # A leak can be against WEB-05 in a case that does not name it.
    blamed = {contract for contracts, _ in found.values() for contract in contracts}
    return {name: name not in blamed and not any(name in case["contracts"] for case in SPEC["cases"] if case["id"] in wrong)
            for name in total if name != "timewarp"}


def ask(address, database):
    silent = 0

    def send(address, case):
        nonlocal silent
        if silent == 3:
            return {"status": "not asked, because three requests in a row had no answer", "headers": [], "body": ""}
        try:
            answer = record.send(address, case)
            silent = 0
            return answer
        except (OSError, http.client.HTTPException, UnicodeDecodeError) as error:
            if case is SPEC["cases"][0]:
                raise RuntimeError(f"{address} did not answer: {error!r}")
            silent += 1
            return {"status": f"no usable answer: {error!r}", "headers": [], "body": ""}

    return record.ask_all(address, database, send)


def check_database(container):
    """Refuses a wrong container before it is stopped, and a database that is not fresh."""
    query = ("SELECT (SELECT count(*) FROM employee) || ' employees, ' || (SELECT count(*) FROM punch_event) "
             "|| ' events, ' || (SELECT count(*) FROM site) || ' sites'")
    done = subprocess.run(["docker", "exec", container, "psql", "-U", "timewarp", "-d", "timewarp", "-tAc", query],
                          capture_output=True)
    if done.returncode:
        raise RuntimeError(f"{container} is not a running timewarp database:\n{done.stderr.decode(errors='replace')}")
    if done.stdout.decode().strip() != "0 employees, 0 events, 3 sites":
        raise RuntimeError(f"{container} is not fresh. It holds {done.stdout.decode().strip()}, not 0, 0 and 3")


def stored_answers():
    return json.loads((record.HERE / "answers" / f"{MODE}.json").read_text(encoding="utf-8"))


def prove(source):
    import test_compare
    failed = not unittest.TextTestRunner().run(unittest.defaultTestLoader.loadTestsFromModule(test_compare)).wasSuccessful()

    image = record.build(source)
    jobs = {"one": {}, "two": {}, "planted": SPEC["planted"]["settings"]}
    with concurrent.futures.ThreadPoolExecutor(len(jobs)) as pool:
        one, two, planted = pool.map(lambda job: record.record(image, MODE, job, jobs[job]), jobs)

    def expect(what, wrong):
        nonlocal failed
        failed |= bool(wrong)
        print(f"{'FAILED' if wrong else 'ok':7}{what}" + (f": {wrong}" if wrong else ""))

    expect("the original equals its stored answers", compare(stored_answers(), one, same_program=True))
    expect("two copies of the original are equal", compare(one, two, same_program=True))
    stricter = set(compare(one, two)) ^ set(SPEC["stricter"]["cases"])
    expect(f"as a candidate, Spring fails the {len(SPEC['stricter']['cases'])} cases where WEB-05 is stricter, and no other",
           sorted(stricter))
    found = compare(one, planted, same_program=True)
    for contract, case, part in SPEC["planted"]["reported"]:
        contracts, faults = found.get(case, ([], []))
        seen = contract in contracts and part in [name for name, _ in faults]
        expect(f"the planted fault against {contract} is reported", "" if seen else f"no difference in {part} of {case}")
    judged = {contract for case in SPEC["cases"] for contract in case["contracts"]}
    expect("every judged contract has a planted fault", sorted(judged ^ {row[0] for row in SPEC["planted"]["reported"]}))
    return 1 if failed else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("addresses", nargs="*", metavar="address", help='original and candidate, or "stored" and candidate')
    parser.add_argument("--databases", nargs="+", default=[], help="the database container of each running program")
    parser.add_argument("--same-program", action="store_true", help="the candidate is a copy of the original")
    parser.add_argument("--result", metavar="FILE", help="write which contracts hold, for scripts/contracts.py")
    parser.add_argument("--prove", metavar="FOLDER", help="the folder that holds the timewarp repository")
    options = parser.parse_args()
    if options.result and (options.prove or options.same_program):
        parser.error("--result is for a port")
    if options.prove:
        return prove(options.prove)

    running = [address for address in options.addresses if address != "stored"]
    if len(options.addresses) != 2 or options.addresses[1] == "stored" or len(set(running)) != len(running) \
            or len(set(options.databases)) != len(running) or len(options.databases) != len(running):
        parser.error("give two different addresses, and one database container for each program that runs")
    for container in options.databases:
        check_database(container)
    with concurrent.futures.ThreadPoolExecutor(2) as pool:
        answers = dict(zip(running, pool.map(ask, running, options.databases)))
    original, candidate = (answers.get(address) or stored_answers() for address in options.addresses)
    unlike = compare(stored_answers(), original, same_program=True)
    if unlike:
        raise RuntimeError(f"{options.addresses[0]} does not give the stored answers of the original. Was it started "
                           f"with the settings of {MODE} in requests.json? It differs in: {', '.join(unlike)}")
    found = compare(original, candidate, options.same_program)
    held = report(found)
    if options.result:
        harness.write_result(options.result, "compare.py", held)
    return 1 if found else 0


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    try:
        sys.exit(main())
    except RuntimeError as error:
        sys.exit(f"compare: {error}")
