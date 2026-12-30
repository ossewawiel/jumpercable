"""Starts a program that `jumper::run` runs, asks it to stop as a platform does, and looks at what it left."""
import json
import os
import signal
import subprocess
import sys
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


def start(*arguments):
    flags = subprocess.CREATE_NEW_PROCESS_GROUP if windows else 0
    return subprocess.Popen([program, *arguments], stdout=subprocess.PIPE, stderr=subprocess.PIPE, creationflags=flags)


def until_ready(running):
    line = running.stdout.readline().decode()
    while "ready" not in line:
        assert line, "the program ended before it was ready"
        line = running.stdout.readline().decode()


def finish(running, limit=10):
    began = time.monotonic()
    out, err = running.communicate(timeout=limit)
    return running.returncode, out.decode(), err.decode(), time.monotonic() - began


running = start()
until_ready(running)
running.send_signal(ask)
code, out, err, took = finish(running)
lines = [json.loads(line) for line in out.splitlines() if line.startswith("{")]
check("a stop request ends the program with 0", code == 0 and err == "", (code, err))
check("the stop comes in its order", [line["message"] for line in lines][-3:] == ["stopping", "worker gone", "stopped"], out)
check("static objects are destroyed after a clean stop", "static objects destroyed" in out, out)

running = start("--test.mode=slow-start")
time.sleep(0.4)
running.send_signal(ask)
code, out, err, took = finish(running)
check("a request during the start waits for its end", code == 0 and "ready for slow-start" in out and "stopped" in out, (code, out, err))

running = start("--test.mode=bad-start")
code, out, err, took = finish(running)
check("a failed start gives 1 and its report", code == 1 and "JUMPER-APP-0001" in err and "JUMPER-APP-0002" in err and "no luck" in err, (code, err))

running = start("--test.mod=x", "--jumper.stop.timeout=soon")
code, out, err, took = finish(running)
check("every fault of the settings is reported", code == 1 and "JUMPER-CFG-0001" in err and "JUMPER-CFG-0002" in err and "did you mean test.mode?" in err, (code, err))

running = start("--test.mode=stuck", "--jumper.stop.timeout=300ms")
until_ready(running)
running.send_signal(ask)
code, out, err, took = finish(running)
check("a stuck component is named, and the program ends with 1", code == 1 and "JUMPER-APP-0003" in err and "Worker" in err and took < 5, (code, err, took))
check("nothing is destroyed under a stuck thread", "worker gone" not in out and "static objects destroyed" not in out, out)
check("the log is written to its end", "stopping" in out, out)

running = start("--test.mode=stuck", "--jumper.stop.timeout=60s")
until_ready(running)
running.send_signal(ask)
time.sleep(0.5)
running.send_signal(ask)
code, out, err, took = finish(running)
check("a second request ends the program at once with 1", code == 1 and took < 5, (code, took))

sys.exit(1 if faults else 0)
