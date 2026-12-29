"""What the judges share: start a program, watch it from outside, compare its answers by contract, and prove the faults.

A judge is a script such as lifecycle.py. It gives a Judge its folder, its steps and the way to open a scenario.
"""
import argparse
import collections
import concurrent.futures
import contextlib
import http.client
import json
import os
import pathlib
import re
import shlex
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import threading
import time

HERE = pathlib.Path(__file__).resolve().parent
LIMIT_SECONDS = 30
AT_ONCE = 4


class Program:
    """One run of a probe program in its own folder and on its own port.

    names translates a setting such as {port}. Its value may end in "=text", and that text then goes before each value.
    """

    def __init__(self, options, names, scenario, plant):
        self.names = names
        self.folder = tempfile.TemporaryDirectory(ignore_cleanup_errors=True)
        for name, text in scenario.get("files", {}).items():
            path = pathlib.Path(self.folder.name, name)
            path.parent.mkdir(exist_ok=True)
            path.write_text(text, encoding="utf-8")
        with socket.socket() as free:
            free.bind(("127.0.0.1", 0))
            self.port = free.getsockname()[1]

        keep = ("PATH", "JAVA_HOME", "SYSTEMROOT", "TEMP", "TMP", "LANG", "LD_LIBRARY_PATH", "ASAN_OPTIONS", "LSAN_OPTIONS",
                "TSAN_OPTIONS", "UBSAN_OPTIONS")
        environment = {name: value for name, value in os.environ.items() if name.upper() in keep}
        environment.update({self.in_environment(name): value for name, value in scenario.get("environment", {}).items()})
        if plant:
            environment["PLANT"] = plant
        arguments = {**scenario.get("arguments", {}), "{port}": str(self.port)}
        command = [*options.program, *[self.argument(name, value) for name, value in arguments.items()]]
        windows = {"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP} if os.name == "nt" else {}
        self.process = subprocess.Popen(command, cwd=self.folder.name, env=environment, stdin=subprocess.DEVNULL,
                                        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, **windows)
        self.output = []
        self.reader = threading.Thread(target=self.read, daemon=True)
        self.reader.start()

    def named(self, name):
        return self.names[name[1:-1]].partition("=")[0] if name.startswith("{") else name

    def argument(self, name, value):
        before = self.names[name[1:-1]].partition("=")[2] if name.startswith("{") else ""
        return f"--{self.named(name)}={before}{value}"

    def in_environment(self, name):
        return self.named(name).replace(".", "_").replace("-", "").upper() if name.startswith("{") else name

    def read(self):
        for line in self.process.stdout:
            self.output.append(line.decode("utf-8", errors="replace").rstrip())

    def journal(self):
        return [line[6:] for line in list(self.output) if line.startswith("PROBE ")]

    def ask(self, method, path, body=None):
        connection = http.client.HTTPConnection("127.0.0.1", self.port, timeout=20)
        try:
            data = None if body is None else json.dumps(body).encode()
            connection.request(method, path, data, {"Content-Type": "application/json"} if data else {})
            answer = connection.getresponse()
            return answer.status, answer.read().decode("utf-8", errors="replace")
        finally:
            connection.close()

    def status(self):
        try:
            return self.ask("GET", "/actuator/health/readiness")[0]
        except ConnectionRefusedError:
            return "refused"
        except (OSError, http.client.HTTPException) as error:
            return f"no answer: {type(error).__name__}"

    def wait(self, what, true):
        end = time.monotonic() + LIMIT_SECONDS
        while not true():
            if self.process.poll() is not None:
                raise Unexpected(f"the program ended with {self.process.returncode} before {what}")
            if time.monotonic() > end:
                raise Unexpected(f"after {LIMIT_SECONDS} seconds, still not {what}")
            time.sleep(0.02)

    def ready(self):
        self.wait("ready", lambda: self.status() == 200)

    def ask_to_stop(self):
        self.process.send_signal(signal.CTRL_BREAK_EVENT if os.name == "nt" else signal.SIGTERM)

    def ended(self):
        try:
            code = self.process.wait(LIMIT_SECONDS)
        except subprocess.TimeoutExpired:
            raise Unexpected(f"the program still runs {LIMIT_SECONDS} seconds after it had to stop")
        self.reader.join(5)
        return code

    def close(self):
        if self.process.poll() is None:
            self.process.kill()
            self.process.wait()
        self.reader.join(5)
        self.folder.cleanup()


class Unexpected(Exception):
    """The program did something that ends the scenario. The text is then the answer."""


def ended_badly(program):
    """Waits for a start that must fail. Returns the exit code, or None if the program became ready."""
    end = time.monotonic() + LIMIT_SECONDS
    while program.process.poll() is None:
        if program.status() == 200:
            return None
        if time.monotonic() > end:
            raise Unexpected(f"after {LIMIT_SECONDS} seconds, the program has neither started nor ended")
        time.sleep(0.02)
    return program.ended()


def command(text):
    """Splits a command. Its first word may be a path from the caller's folder, although each run has its own folder."""
    if os.name == "nt":  # There a backslash belongs to the path, and only double quotes quote.
        words = [word.replace('"', "") for word in re.findall(r'(?:[^\s"]|"[^"]*")+', text)]
    else:
        words = shlex.split(text)
    found = shutil.which(words[0]) if words else None
    if not found:
        raise argparse.ArgumentTypeError(f"no program found for {text!r}")
    return [str(pathlib.Path(found).absolute()), *words[1:]]


class Judge:
    """steps maps a name to a function of (subject, scenario, options). open gives the subject of one scenario."""

    def __init__(self, script, folder, steps, reference_program, reference_options=(), needs_metadata=False):
        self.script = pathlib.Path(script).name
        self.about = sys.modules["__main__"].__doc__
        self.folder = HERE / folder
        self.spec = json.loads((self.folder / "scenarios.json").read_text(encoding="utf-8"))
        self.steps = steps
        self.reference_program = reference_program
        self.reference_options = list(reference_options)
        self.needs_metadata = needs_metadata

    @contextlib.contextmanager
    def surroundings(self, options):
        """What all scenarios of one run share."""
        yield

    @contextlib.contextmanager
    def open(self, options, scenario, plant):
        program = Program(options, self.spec["names"][options.kind], scenario, plant)
        try:
            yield program
        finally:
            program.close()

    def spoil(self, fault, answer):
        """Plants a fault that the reference cannot plant itself."""

    def stored(self):
        return json.loads((self.folder / "answers.json").read_text(encoding="utf-8"))

    def observe(self, options, scenario, plant=None):
        subject = None
        try:
            with self.open(options, scenario, plant) as subject:
                return {step: self.steps[step](subject, scenario, options) for step in scenario["steps"]}
        except Unexpected as unexpected:
            problem = str(unexpected)
        except (OSError, http.client.HTTPException, LookupError, TypeError, ValueError, AttributeError, StopIteration) as error:
            problem = f"an answer has another form: {type(error).__name__}: {error}"
        return {"unexpected": problem, "last lines": subject.output[-5:] if subject else []}

    def observe_all(self, options):
        with concurrent.futures.ThreadPoolExecutor(AT_ONCE) as pool:
            return dict(zip((scenario["id"] for scenario in self.spec["scenarios"]),
                            pool.map(lambda scenario: self.observe(options, scenario), self.spec["scenarios"])))

    def expected_of_a_port(self):
        answers = self.stored()
        for rule in self.spec["stricter"]:
            answers[rule["scenario"]][rule["step"]].update(rule["expected"])
        return answers

    def report(self, found):
        total = collections.Counter(contract for scenario in self.spec["scenarios"] for contract in scenario["contracts"])
        contracts = {scenario["id"]: scenario["contracts"] for scenario in self.spec["scenarios"]}
        for contract, count in sorted(total.items()):
            wrong = [name for name in found if contract in contracts[name]]
            print(f"{contract:8}{count:3} scenarios, " + (f"{len(wrong)} DIFFER" if wrong else "equal"))
        for name, (expected, answer) in found.items():
            print(f"\n{name} ({', '.join(contracts[name])})")
            for step in dict.fromkeys([*(expected or {}), *answer]):
                one, two = (expected or {}).get(step), answer.get(step)
                if one != two:
                    print(f"  {step}:\n    expected  {json.dumps(one, ensure_ascii=False)}\n"
                          f"    program   {json.dumps(two, ensure_ascii=False)}")
        print("\nNot judged at all:")
        for contract, what in self.spec["not_judged"].items():
            print(f"  {contract}: {what}")
        return {contract: not any(contract in contracts[name] for name in found) for contract in total}

    def prove(self, options):
        """Runs each planted scenario with its fault. The stored answers must not accept it.

        A fault is named by its contract, plus a part when one contract needs more than one fault. It belongs to one
        scenario or to a list of them.
        """
        stored = self.stored()
        scenarios = {scenario["id"]: scenario for scenario in self.spec["scenarios"]}
        planted = [(fault, name) for fault, names in self.spec["planted"].items()
                   for name in ([names] if isinstance(names, str) else names)]

        def differs(pair):
            fault, scenario = pair[0], scenarios[pair[1]]
            contract = fault.split()[0]
            answer = self.observe(options, scenario, fault)
            self.spoil(fault, answer)
            caught = contract in scenario["contracts"] and "unexpected" not in answer and answer != stored[scenario["id"]]
            return caught, answer

        with concurrent.futures.ThreadPoolExecutor(AT_ONCE) as pool:
            seen = dict(zip(planted, pool.map(differs, planted)))
        for (fault, name), (caught, answer) in seen.items():
            print(f"{'ok' if caught else 'FAILED':7}the planted fault against {fault} in {name}: {json.dumps(answer)[:230]}")
        judged = {contract for scenario in self.spec["scenarios"] for contract in scenario["contracts"]}
        missing = judged ^ {fault.split()[0] for fault, _ in planted}
        print(f"{'FAILED' if missing else 'ok':7}every judged contract has a planted fault {sorted(missing) or ''}")
        never = [name for name in scenarios if name not in {name for _, name in planted}]
        print(f"{'FAILED' if never else 'ok':7}every scenario has a planted fault {never or ''}")
        return 0 if all(caught for caught, _ in seen.values()) and not missing and not never else 1

    def reference(self, options):
        """Runs the judge beside the Spring reference, inside its container."""
        image = f"jumper-{self.folder.name}-reference"
        built = subprocess.run(["docker", "build", "-q", "-t", image, str(self.folder / "reference")], capture_output=True)
        if built.returncode:
            sys.exit("the reference does not build:\n" + built.stderr.decode(errors="replace")[-3000:])
        mode = ["--record"] if options.record else ["--prove"] if options.prove else []
        done = subprocess.run(
            ["docker", "run", "--rm", "--init", "--cpus", "6", "--entrypoint", "python3", "-v", f"{HERE}:/judge:ro", image,
             "-B", f"/judge/{self.script}", "--kind", "spring", "--program", self.reference_program,
             *self.reference_options, "--same-program", *mode],
            stdout=subprocess.PIPE if options.record else None)
        if options.record and done.returncode == 0:
            (self.folder / "answers.json").write_bytes(done.stdout)
            print(f"{len(self.spec['scenarios'])} scenarios recorded, equal in two runs")
        return done.returncode

    def main(self):
        sys.stdout.reconfigure(encoding="utf-8", newline="\n")
        parser = argparse.ArgumentParser(description=self.about, formatter_class=argparse.RawDescriptionHelpFormatter)
        parser.add_argument("--reference", action="store_true", help="judge the Spring reference in its container")
        parser.add_argument("--record", action="store_true", help="store the answers of the reference")
        parser.add_argument("--prove", action="store_true", help="run the planted faults")
        parser.add_argument("--program", type=command, help="the command that starts the probe program")
        parser.add_argument("--kind", choices=self.spec["names"], help="whose names and documents the program uses")
        if self.needs_metadata:
            parser.add_argument("--metadata", help="the file that describes the program's settings")
        parser.add_argument("--result", metavar="FILE", help="write which contracts hold, for scripts/contracts.py")
        parser.add_argument("--same-program", action="store_true", help=argparse.SUPPRESS)
        options = parser.parse_args()
        if options.result and (options.reference or options.same_program or options.kind == "spring" or options.prove or options.record):
            parser.error("--result is for a program of Jumpercable")
        if options.reference:
            return self.reference(options)
        if not (options.program and options.kind and (options.metadata if self.needs_metadata else True)):
            parser.error("give --reference, or --program with " + ("--kind and --metadata" if self.needs_metadata else "--kind"))
        with self.surroundings(options):
            if options.prove:
                return self.prove(options)
            answers = self.observe_all(options)
            if options.record:
                unstable = compare(answers, self.observe_all(options))
                json.dump(unstable or answers, sys.stderr if unstable else sys.stdout, ensure_ascii=False, indent=1,
                          sort_keys=True)
                print()
                return 1 if unstable else 0
        found = compare(self.stored() if options.same_program else self.expected_of_a_port(), answers)
        held = self.report(found)
        if options.result:
            write_result(options.result, self.script, held)
        return 1 if found else 0


def write_result(file, judge, held):
    pathlib.Path(file).write_text(json.dumps({"judge": judge, "contracts": held}, indent=1), encoding="utf-8")


def compare(expected, answers):
    return {name: (expected.get(name), answers[name]) for name in answers if expected.get(name) != answers[name]}
