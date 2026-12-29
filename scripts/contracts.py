"""Keeps the list of contracts, their tests and their score (QA-01, BD-05).

    python scripts/contracts.py                        list each 0.1 contract without a test, or with a part untested
    python scripts/contracts.py --base <commit>        and fail if a contract lost a judge, or if the score was edited
    python scripts/contracts.py --score <files>        print features.json, from what the judges wrote with --result

On a branch, <commit> is where the branch began: $(git merge-base HEAD origin/main). origin/main itself may hold a newer
score, and then the score looks edited.
Only .github/workflows/score.yml writes features.json, and it always works out the whole file again.
"""
import argparse
import ast
import collections
import json
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
SCORE = "features.json"
CONTRACTS = "docs/spec/03-contracts.md"
PROGRAMME = "docs/releases/0.1/programme.md"
JUDGES = "tests/acceptance/judges.json"  # A file, so that a change to it cannot hide what the base commit tested


def here(path):
    file = ROOT / path
    return file.read_text(encoding="utf-8") if file.exists() else None


def at(commit):
    """Reads files as they were at a commit."""
    subprocess.run(["git", "rev-parse", "--verify", "-q", commit + "^{commit}"], cwd=ROOT, check=True, capture_output=True)

    def read(path):
        if not subprocess.run(["git", "ls-tree", commit, "--", path], cwd=ROOT, check=True, capture_output=True).stdout:
            return None
        done = subprocess.run(["git", "show", f"{commit}:{path}"], cwd=ROOT, check=True, capture_output=True)
        return done.stdout.decode("utf-8").replace("\r\n", "\n")
    return read


def specified(read):
    return re.findall(r"^\| ([A-Z]{3,4}-\d{2}) \|", read(CONTRACTS), re.M)


def promised(read):
    """The contracts of 0.1, in the order of the programme."""
    text = read(PROGRAMME).split("**Contracts in 0.1:**")[1].split("**Contracts left out:**")[0]
    return list(dict.fromkeys(re.findall(r"\b[A-Z]{3,4}-\d{2}\b", text)))


def script(judge):
    return str(pathlib.PurePosixPath(JUDGES).with_name(judge))


def runs(text):
    """Whether a script does anything when it is started. One that only imports and defines things judges nothing."""
    idle = (ast.Import, ast.ImportFrom, ast.FunctionDef, ast.AsyncFunctionDef, ast.ClassDef, ast.Assign, ast.AnnAssign, ast.Pass)
    try:
        steps = ast.parse(text).body
    except (SyntaxError, ValueError):
        return False
    return any(not isinstance(step, idle) and not (isinstance(step, ast.Expr) and isinstance(step.value, ast.Constant))
               for step in steps)


def entries(read):
    """The entries of judges.json that have the right form, and the names of the others."""
    sound, wrong = {}, []
    for judge, where in json.loads(read(JUDGES) or "{}").items():
        uses = where.get("uses", []) if isinstance(where, dict) else None
        if (isinstance(uses, list) and {"file", "tests"} <= set(where) <= {"file", "tests", "uses"}
                and all(isinstance(text, str) for text in (where["file"], where["tests"], *uses))):
            sound[judge] = where
        else:
            wrong.append(judge)
    return sound, wrong


def tests_of(read, where):
    """The list of tests that an entry of judges.json names, or None when it is not there."""
    tests = json.loads(read(where["file"]) or "{}").get(where["tests"])
    return tests if isinstance(tests, list) else None


def broken(read):
    """Entries of judges.json that judge less than they say."""
    sound, wrong = entries(read)
    found = [f"the entry of {judge} in {JUDGES} needs file and tests, and may have a list uses" for judge in wrong]
    for judge, where in sound.items():
        text = read(script(judge))
        if text is None:
            found.append(f"{judge} is not there")
        elif not runs(text):
            found.append(f"{judge} runs nothing")
        missing = [path for path in (where["file"], *where.get("uses", [])) if read(path) is None]
        found += [f"{judge} names {path}, which is not there" for path in missing]
        if where["file"] not in missing and tests_of(read, where) is None:
            found.append(f"{judge} names the list {where['tests']!r}, which is not in {where['file']}")
    return found


def tested(read):
    """{contract: {judge: how many tests}}, and {contract: what no judge covers}."""
    judges, gaps = {}, {}
    for judge, where in entries(read)[0].items():
        if not runs(read(script(judge)) or ""):
            continue  # A list of tests that nothing runs is not a test.
        for test in tests_of(read, where) or []:
            for contract in test["contracts"]:
                judges.setdefault(contract, collections.Counter())[judge] += 1
        for contract, gap in json.loads(read(where["file"]) or "{}").get("not_judged", {}).items():
            gaps.setdefault(contract, []).append(gap)
    return judges, gaps


def faults(now, base=None):
    known, (judges, gaps) = set(specified(now)), tested(now)
    found = broken(now)
    found += [f"{contract} is not in {CONTRACTS}" for contract in sorted({*promised(now), *judges, *gaps} - known)]
    if base:
        found += [f"{contract} lost its test in {judge}" for contract, before in sorted(tested(base)[0].items())
                  for judge in sorted(set(before) - set(judges.get(contract, ())))]
        if now(SCORE) != base(SCORE):
            found.append(f"{SCORE} was edited. Only the run on GitHub may change it")
    return found


def changed_tests(judge, tests, before):
    """Compares the content of each test. An id that is used twice keeps both."""
    def by_id(tests):
        found = {}
        for test in tests:
            found.setdefault(test.get("id"), []).append(test)
        return found
    one, two = by_id(before), by_id(tests)
    found = [f"{judge} lost its test {name}" for name in one if name not in two]
    found += [f"the test {name} in {judge} changed" for name in one if name in two and one[name] != two[name]]
    if [name for name in one if name in two] != [name for name in two if name in one]:
        found.append(f"the tests in {judge} have another order")  # They can share one database.
    return found


def changed_judges(now, base):
    """Everything that decides what a judge accepts: its tests, its rules, its script and the files that it uses."""
    judges, (judges_before, wrong) = entries(now)[0], entries(base)
    found = [f"the base has a wrong entry for {judge} in {JUDGES}, so its tests were not compared" for judge in wrong]
    files = []
    for judge, before in judges_before.items():
        where = judges.get(judge)
        if where is None:
            found.append(f"{judge} left {JUDGES}")
            continue
        if where != before:
            found.append(f"the entry of {judge} in {JUDGES} changed")
        found += changed_tests(judge, tests_of(now, where) or [], tests_of(base, before) or [])
        compared = {"not_judged", *({where["tests"]} & {before["tests"]})}  # Another name can hide an emptied list.
        rules, rules_before = (json.loads(read(entry["file"]) or "{}") for read, entry in ((now, where), (base, before)))
        found += [f"{key} in {where['file']} changed" for key in dict.fromkeys([*rules_before, *rules])
                  if key not in compared and rules.get(key) != rules_before.get(key)]
        files += [script(judge), *before.get("uses", []), *where.get("uses", [])]
    return found + [f"{file} changed" for file in dict.fromkeys(files) if base(file) not in (None, now(file))]


def weaker(now, base):
    """What may be right, but what a reviewer must see."""
    (judges, gaps), (judges_before, gaps_before) = tested(now), tested(base)
    left = [f"{contract} left the list of 0.1 in {PROGRAMME}" for contract in promised(base) if contract not in promised(now)]
    if not base(JUDGES):
        return [f"the base has no {JUDGES}, so no test was compared", *left]
    found = [f"{contract} has {judges[contract][judge]} tests in {judge}, and had {count}"
             for contract, before in sorted(judges_before.items()) for judge, count in sorted(before.items())
             if 0 < judges.get(contract, {}).get(judge, 0) < count]
    found = left + found + [f"{contract} no longer has the gap: {gap}" for contract, before in sorted(gaps_before.items())
                            for gap in before if gap not in gaps.get(contract, [])]
    return found + changed_judges(now, base)


def score(now, results):
    """A contract is proven when every judge that tests it found no difference, and no part of it is untested."""
    judges, gaps = tested(now)
    return {contract: contract in judges and contract not in gaps
            and all(results.get(judge, {}).get(contract) is True for judge in judges[contract])
            for contract in promised(now)}


def results_of(files, known):
    results = {}
    for file in files:
        one = json.loads(pathlib.Path(file).read_text(encoding="utf-8"))
        if one["judge"] not in known or one["judge"] in results:
            sys.exit(f"{file}: {one['judge']} is unknown, or gave two results")
        results[one["judge"]] = one["contracts"]
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--base", metavar="COMMIT", help="compare with this commit")
    parser.add_argument("--score", nargs="*", metavar="FILE", help="print the score from these results")
    options = parser.parse_args()
    if options.score is not None:
        if broken(here):  # Its veto would be gone from the score too.
            sys.exit("no score: " + ". ".join(broken(here)))
        print(json.dumps(score(here, results_of(options.score, json.loads(here(JUDGES)))), indent=1))
        return 0
    judges, gaps = tested(here)
    contracts = promised(here)
    without = [contract for contract in contracts if contract not in judges]
    partly = [contract for contract in contracts if contract in judges and contract in gaps]
    print(f"{len(contracts)} contracts in 0.1: {len(contracts) - len(without) - len(partly)} tested, "
          f"{len(partly)} partly tested, {len(without)} without a test")
    print("without a test: " + ", ".join(without))
    for contract in partly:
        print(f"{contract} is not tested in full: {' '.join(gaps[contract])}")
    base = at(options.base) if options.base else None
    for change in weaker(here, base) if base else []:
        print("LOOK   " + change)
    found = faults(here, base)
    for fault in found:
        print("FAILED " + fault)
    return 1 if found else 0


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8", newline="\n")
    sys.exit(main())
