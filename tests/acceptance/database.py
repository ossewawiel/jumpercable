"""Judges how a program uses a real PostgreSQL: rows, kinds of error, the connection pool and migrations.

    python tests/acceptance/database.py --program "<command>" --kind <kind>    judge a program
    python tests/acceptance/database.py --reference            the Spring reference must give the stored answers
    python tests/acceptance/database.py --reference --record   store its answers. Two runs must agree
    python tests/acceptance/database.py --reference --prove    every scenario must report its planted faults

database-probe/PROBE.md says what a probe program does. Every scenario gets a database of its own. The judge needs
Docker for PostgreSQL, and Python 3.9 or newer.
"""
import concurrent.futures
import contextlib
import itertools
import json
import os
import re
import subprocess
import sys
import time

from harness import HERE, Judge, Program, Unexpected, ended_badly

# The same image that the reference is built on.
POSTGRES = re.search(r"^FROM (postgres:\S+)", (HERE / "database-probe" / "reference" / "Dockerfile").read_text(), re.M)[1]


class Case:
    """One scenario: its database, and every program that it starts."""

    numbers = itertools.count(1)

    def __init__(self, judge, options, scenario, plant):
        self.names = judge.spec["names"][options.kind]
        self.server, self.options, self.scenario, self.plant = options.server, options, scenario, plant
        self.database = f"judge_{next(self.numbers)}"
        self.programs = []
        self.server.sql(f"create database {self.database}")
        self.tables = judge.spec["tables"]

    @property
    def output(self):
        return self.programs[-1].output if self.programs else []

    def start(self, migrations=None):
        arguments = {"{database}": f"{self.server.address}/{self.database}", "{user}": "postgres", "{password}": "judge",
                     "{migrations}": "migrations", "{pool-size}": "4", **self.scenario.get("arguments", {})}
        files = {f"migrations/{name}": text for name, text in (migrations or self.tables).items()}
        self.programs.append(Program(self.options, self.names, {"arguments": arguments, "files": files}, self.plant))
        return self.programs[-1]

    def ready(self):
        program = self.start()
        program.ready()
        return program

    def sql(self, text):
        return self.server.sql(text, self.database)

    def sleeping(self):
        return self.sql("select count(*) from pg_stat_activity where datname = current_database() and state = 'active' "
                        "and query like '%pg_sleep%' and pid <> pg_backend_pid()")

    def result(self, answer):
        """What a piece of work ended with: "done", or the kind of error and the database's own code."""
        status, text = answer
        if status == 200:
            return "done"
        body = json.loads(text)
        return {"kind": KINDS[self.options.kind].get(body["kind"], body["kind"]), "code": body["code"]}

    def close(self):
        for program in self.programs:
            program.close()
        self.server.sql(f"drop database {self.database} with (force)")


# Each kind of program has its own names for the kinds of error, and its own words for the state of the pool.
KINDS = {"spring": {
    "DuplicateKeyException": "duplicate key", "DataIntegrityViolationException": "broken reference",
    "PessimisticLockingFailureException": "deadlock", "CannotAcquireLockException": "serialisation failure",
    "QueryTimeoutException": "timeout", "DataAccessResourceFailureException": "lost connection",
    "CannotGetJdbcConnectionException": "no free connection"}}


def spring_pool(text):
    size, used = re.search(r"total=(\d+)", text), re.search(r"active=(\d+)", text)
    return {"size": size and int(size[1]), "in use": used and int(used[1])}


POOL = {"spring": spring_pool}


# Steps. Each returns what a person outside the program can see.

def rows(case, scenario, options):
    program = case.ready()
    status, text = program.ask("GET", f"/rows/{scenario['select']}")
    if status == 200:
        return {"rows": json.loads(text)}
    return {"refused, and named": [name for name in scenario.get("named", []) if name in json.loads(text)["text"]]}


def run(case, scenario, options):
    return case.result(case.ready().ask("POST", f"/run/{scenario['work']}"))


def run_together(case, scenario, options):
    """Sends two pieces of work at once. Which of them loses is chance, so the answers are sorted."""
    program = case.ready()
    with concurrent.futures.ThreadPoolExecutor(2) as pool:
        answers = list(pool.map(lambda work: case.result(program.ask("POST", f"/run/{work}")), scenario["together"]))
    return sorted(answers, key=str)


def lose_connection(case, scenario, options):
    """Ends every connection of the pool while it works, so later work cannot get one that was spared."""
    program = case.ready()
    with concurrent.futures.ThreadPoolExecutor(2) as pool:
        running = [pool.submit(program.ask, "POST", "/run/hold") for _ in range(2)]
        program.wait("at work in the database", lambda: case.sleeping() == "2")
        case.sql("select pg_terminate_backend(pid) from pg_stat_activity where datname = current_database() "
                 "and query like '%pg_sleep%' and pid <> pg_backend_pid()")
        lost = [case.result(one.result()) for one in running]
    return {"running work": lost, "next work": [case.result(program.ask("POST", "/run/nothing")) for _ in range(2)]}


def exhaust_pool(case, scenario, options):
    """Asks for a third connection while two are held. Whether one comes free in time depends on {pool-wait}."""
    program = case.ready()
    with concurrent.futures.ThreadPoolExecutor(2) as pool:
        holding = [pool.submit(program.ask, "POST", "/run/hold") for _ in range(2)]
        program.wait("holding two connections", lambda: case.sleeping() == "2")
        begin = time.monotonic()
        third = program.ask("POST", "/run/nothing")
        waited = time.monotonic() - begin
        connections = int(case.sql("select count(*) from pg_stat_activity where datname = current_database() "
                                   "and pid <> pg_backend_pid()"))
        held = [case.result(one.result()) for one in holding]
    result = case.result(third)
    if result != "done":  # The pool refuses, not the database, so there is no database code to compare.
        result = {"kind": result["kind"], "pool": POOL[options.kind](json.loads(third[1])["text"]),
                  "waited about 0.5 seconds": 0.4 < waited < 2}
    return {"third work": result, "at most two connections": connections <= 2, "first two": held, "afterwards": case.result(program.ask("POST", "/run/nothing"))}


def starts(case, scenario, options):
    """Starts the program again and again on one database. The files change between starts."""
    def applied():
        exists = case.sql("select to_regclass('applied') is not null") == "t"
        return exists and case.sql("select string_agg(name, ', ' order by id) from applied")

    def watch(program):
        code = ended_badly(program)
        if code is None:  # What a program finds at the moment that it calls itself ready.
            return {"ready with": applied()}
        return {"exit code is zero": code == 0,
                "named": [name for name in scenario.get("named", []) if name in "\n".join(program.output)]}

    seen, migrations = [], {}
    for start in scenario["starts"]:
        migrations = {**migrations, **start.get("files", {})}
        programs = [case.start(migrations) for _ in range(start.get("replicas", 1))]
        with concurrent.futures.ThreadPoolExecutor(len(programs)) as pool:
            ends = list(pool.map(watch, programs))
        for program in programs:
            program.close()
        seen.append({"programs": ends, "applied": applied()})
    return seen


class Local:
    """PostgreSQL inside the container of the reference."""

    def start(self):
        self.process = subprocess.Popen(["docker-entrypoint.sh", "postgres"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.psql = ["psql", "-h", "127.0.0.1", "-U", "postgres"]
        os.environ["PGPASSWORD"] = "judge"
        self.address = "127.0.0.1:5432"

    def sql(self, text, database="postgres"):
        done = subprocess.run([*self.psql, "-qAtX", "-v", "ON_ERROR_STOP=1", "-d", database, "-c", text],
                              capture_output=True)
        if done.returncode:
            raise Unexpected("psql: " + done.stderr.decode(errors="replace").strip())
        return done.stdout.decode().strip()

    def stop(self):
        self.process.terminate()
        self.process.wait(30)


class Container(Local):
    """PostgreSQL in a container of its own, for a program that runs on this computer."""

    def __init__(self):
        self.name = f"jumper-judge-{os.getpid()}-postgres"

    def start(self):
        self.docker("run", "-d", "--rm", "--name", self.name, "--tmpfs", "/var/lib/postgresql/data",
                    "-e", "POSTGRES_PASSWORD=judge", "-p", "127.0.0.1::5432", POSTGRES)
        # The image first runs a server for its own set-up, which listens on no network address. So ask by address.
        self.psql = ["docker", "exec", "-e", "PGPASSWORD=judge", self.name, "psql", "-h", "127.0.0.1", "-U", "postgres"]
        self.address = self.docker("port", self.name, "5432/tcp").splitlines()[0]

    @staticmethod
    def docker(*command):
        done = subprocess.run(["docker", *command], capture_output=True)
        if done.returncode:
            sys.exit("database: docker " + command[0] + ": " + done.stderr.decode(errors="replace").strip())
        return done.stdout.decode().strip()

    def stop(self):
        # After an early interrupt the container may still be on its way, so look for it more than once.
        for _ in range(20):
            if subprocess.run(["docker", "rm", "-f", "-v", self.name], capture_output=True).stdout.strip():
                return
            time.sleep(0.25)


class Database(Judge):
    @contextlib.contextmanager
    def surroundings(self, options):
        options.server = Local() if options.same_program else Container()
        try:
            options.server.start()
            end = time.monotonic() + 60
            while True:
                try:
                    options.server.sql("select 1")
                    break
                except Unexpected as error:
                    if time.monotonic() > end:
                        sys.exit(f"database: PostgreSQL does not start: {error}")
                    time.sleep(0.2)
            yield
        finally:
            options.server.stop()

    @contextlib.contextmanager
    def open(self, options, scenario, plant):
        case = Case(self, options, scenario, plant)
        try:
            yield case
        finally:
            case.close()


STEPS = {"rows": rows, "run": run, "run-together": run_together, "lose-connection": lose_connection,
         "exhaust-pool": exhaust_pool, "starts": starts}

if __name__ == "__main__":
    sys.exit(Database(
        __file__, "database-probe", STEPS,
        reference_program="java -XX:TieredStopAtLevel=1 -XX:AOTCache=/probe/probe.aot -jar /probe/app/probe.jar").main())
