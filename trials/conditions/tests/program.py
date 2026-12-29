"""Runs the programs. APP-05: byte for byte the same report for each order. APP-06 and CTR-08: what the report says."""
import itertools
import json
import subprocess
import sys

*orders, own = sys.argv[1:]


def run(*command):
    done = subprocess.run(command, capture_output=True, text=True, timeout=30)
    return done.returncode, done.stdout, done.stderr


def read(program, *settings):
    code, out, _ = run(program, "conditions", *settings)
    report = json.loads(out)
    starters = {s["name"]: s for s in report["starters"]}
    used = {c["type"]: c for s in report["starters"] for c in s["components"]}
    return code, report, starters, used


# Every mix of settings, and the settings in both orders too.
choices = [["--store.url=db"], ["--mail.host=smtp"], ["--metrics.enabled=false"]]
seen = set()
for size in range(4):
    for mix in itertools.combinations(choices, size):
        flat = [s for one in mix for s in one]
        answers = {run(p, c, *s) for p in orders for c in ["conditions"] for s in (flat, flat[::-1])}
        assert len(answers) == 1, (flat, answers)
        assert len({run(p, "check", *flat) for p in orders}) == 1
        seen |= answers
assert len(seen) == 8, "a setting that changes nothing proves nothing"

# All set: storage goes first, so files steps aside.
code, report, starters, used = read(orders[0], "--store.url=secret-place", "--mail.host=smtp")
assert code == 0 and report["faults"] == [], report["faults"]
assert all(s["active"] for s in starters.values()) and set(starters) == {"storage", "files", "mail", "web", "metrics", "health"}
assert {t for t, c in used.items() if not c["used"]} == {"FileStore"}, used
assert starters["storage"]["conditions"] == [{"asks": "property store.url", "holds": True, "because": "store.url is set"}]
assert used["FileStore"]["conditions"][0] == {"asks": "missing Store", "holds": False, "because": "SqlStore (from storage) gives Store"}
assert used["Timing"]["conditions"] == [{"asks": "present Metrics", "holds": True, "because": "Metrics (from metrics) gives Metrics"}]
assert used["SqlStore"]["file"].replace("\\", "/").endswith("tests/starter_storage.cpp") and used["SqlStore"]["line"] == 6
assert "secret-place" not in json.dumps(report), "the value of a setting can be a secret"

# Metrics off: what asked about it goes too.
code, report, starters, used = read(orders[1], "--mail.host=smtp", "--metrics.enabled=FALSE")
assert code == 0 and not starters["storage"]["active"] and not starters["metrics"]["active"]
assert starters["storage"]["conditions"][0]["because"] == "store.url is not set"
assert starters["metrics"]["conditions"][0]["because"] == "metrics.enabled is set, but not to true"
assert {t for t, c in used.items() if c["used"]} == {"FileStore", "SmtpMailer", "Server", "StoreCheck"}

# No mail: the fault says which setting brings it.
code, _, err = run(orders[2], "check")
assert code == 1 and "1 fault in" in err
assert "Orders (yours) needs Mailer, and nothing gives it. SmtpMailer (from mail) could, but mail.host is not set" in err, err

# The user's own store replaces both defaults, whatever the settings say.
for settings in (["--mail.host=smtp"], ["--mail.host=smtp", "--store.url=db"]):
    code, report, starters, used = read(own, *settings)
    assert code == 0 and not used["FileStore"]["used"] and not used["SqlStore"]["used"] and used["StoreCheck"]["used"]
    assert used["SqlStore"]["conditions"][0]["because"] == "MemoryStore (yours) gives Store"
    assert [c["type"] for c in report["yours"]] == ["MemoryStore", "Orders"]
print("program: passed")
