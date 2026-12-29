"""Runs the three programs: exit codes, and the graph as JSON that a real parser reads (CTR-07, CTR-10)."""
import json
import subprocess
import sys

good, faulty, broken = sys.argv[1:]


def run(*command):
    done = subprocess.run(command, capture_output=True, text=True, timeout=30)
    return done.returncode, done.stdout, done.stderr


assert run(good) == (0, "", ""), run(good)
assert run(good, "check") == (0, "", "")
code, out, _ = run(good, "graph")
graph = json.loads(out)
assert code == 0 and graph["faults"] == []
parts = {part["type"]: part for part in graph["components"]}
assert set(parts) == {"shop::Clock", "shop::SqlStore", "shop::Orders", "Mailer", "Letters"}, parts
by_id = {part["id"]: part["type"] for part in graph["components"]}
assert [(need["type"], by_id[need["from"]]) for need in parts["shop::Orders"]["needs"]] == [
    ("shop::Store", "shop::SqlStore"), ("shop::Clock", "shop::Clock")]
assert parts["shop::SqlStore"]["as"] == ["shop::SqlStore", "shop::Store", "shop::Named"]
assert parts["shop::SqlStore"]["default_for"] == "shop::Store" and parts["shop::Orders"]["default_for"] is None and parts["shop::SqlStore"]["replaced_by"] is None
assert parts["shop::Orders"]["file"].replace("\\", "/").endswith("tests/module_orders.cpp") and parts["shop::Orders"]["line"] == 4
order = [by_id[i] for i in graph["order"]]
assert order.index("shop::Clock") < order.index("shop::SqlStore") < order.index("shop::Orders")

code, out, err = run(faulty)
assert code == 1 and out == "" and err.startswith("3 faults"), (code, out, err)
assert run(faulty, "check") == (1, "", err)
code, out, _ = run(faulty, "graph")
graph = json.loads(out)
assert code == 1 and graph["order"] is None and [fault["kind"] for fault in graph["faults"]] == ["missing"] * 3, graph

code, out, err = run(broken)
assert code == 1 and "the disk is full" in err, (code, err)
assert run(broken, "graph")[0] == 0  # Nothing is built, so nothing breaks.
assert run(broken, "check") == (0, "", "")
print("program: passed")
