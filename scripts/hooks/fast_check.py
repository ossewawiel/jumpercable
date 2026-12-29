"""Runs the fast check when an agent stops, if its branch changed code (BD-04). Linux and the cloud only.

It refuses with JSON, not with exit code 2. Claude Code takes "No such file" in the error text of a stop hook for a
missing script and lets the agent stop, and a compiler prints those words for every missing header.
"""
import json
import os
import pathlib
import re
import shutil
import signal
import subprocess
import sys
import tempfile

CODE = ["libs", "cmake", "scripts", "tests", "tools", "CMakeLists.txt", "CMakePresets.json"]
SECONDS = 270  # Under the 300 in settings.json, where a hook just ends. The tests pass a shorter limit.


def git(folder: str, *arguments: str, **variables: str) -> str:
    """The answer of git. A failure raises, so that it never reads as "nothing changed"."""
    return subprocess.run(["git", *arguments], cwd=folder, capture_output=True, text=True, check=True,
                          env={**os.environ, **variables}).stdout.strip()


def probe(folder: str, *arguments: str) -> str:
    """The same, for a question that may have no answer."""
    try:
        return git(folder, *arguments)
    except (subprocess.CalledProcessError, OSError):
        return ""


def project_root(cwd: str) -> str:
    """The checkout that the agent works in: its own folder, if that is this project or a worktree of it."""
    def store(folder: str) -> str:
        answer = probe(folder, "rev-parse", "--git-common-dir")
        return os.path.realpath(os.path.join(folder, answer)) if answer else ""

    project = os.environ.get("CLAUDE_PROJECT_DIR") or cwd
    own = probe(cwd, "rev-parse", "--show-toplevel") if store(cwd) and store(cwd) == store(project) else ""
    return own or git(project, "rev-parse", "--show-toplevel")


def tree_of(root: str) -> str:
    """The name git gives to the code as it is now, committed or not. The real index stays untouched."""
    with tempfile.TemporaryDirectory() as folder:
        index = os.path.join(folder, "index")
        git(root, "read-tree", "--empty", GIT_INDEX_FILE=index)
        git(root, "add", "-A", "--", *(path for path in CODE if os.path.exists(os.path.join(root, path))),
            GIT_INDEX_FILE=index)
        return git(root, "write-tree", GIT_INDEX_FILE=index)


def command() -> list[str]:
    check = ["bash", "scripts/check.sh", "fast"]
    if shutil.which("g++") and shutil.which("ninja"):
        version = re.match(r"\d+", subprocess.run(["g++", "-dumpversion"], capture_output=True, text=True).stdout)
        if version and int(version.group()) >= 14:
            return check
    return ["bash", "scripts/lane.sh", "gcc-15", *check]


def run(root: str, seconds: int) -> tuple[bool, str]:
    """Runs the check in its own process group, so that a time limit ends all of it."""
    check = subprocess.Popen(command(), cwd=root, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                             errors="replace", start_new_session=True)
    try:
        output = check.communicate(timeout=seconds)[0]
        return check.returncode == 0, output
    except subprocess.TimeoutExpired:
        os.killpg(check.pid, signal.SIGTERM)  # Docker passes this one on to its container.
        try:
            check.communicate(timeout=5)
        except subprocess.TimeoutExpired:
            os.killpg(check.pid, signal.SIGKILL)
        return False, f"It did not finish in {seconds} seconds. Run it yourself and read the result."


def answer(event: dict) -> dict:
    root = project_root(event.get("cwd") or ".")
    # A commit must not hide a broken build, so the branch's own commits count too. Without a base, all code counts.
    base = probe(root, "merge-base", "HEAD", "origin/main")
    if base and not git(root, "diff", "--name-only", base, "--", *CODE) and not git(root, "status", "--porcelain", "--", *CODE):
        return {}
    tree = tree_of(root)
    marker = pathlib.Path(root, git(root, "rev-parse", "--git-path", "jumper-fast-check-passed"))
    if marker.is_file() and marker.read_text() == tree:
        return {}
    if event.get("stop_hook_active"):
        # It already had one chance to repair this. GitHub gives the final answer, but nobody may miss it.
        return {"systemMessage": "The code as it is now has not passed the fast check."}
    passed, output = run(root, int(sys.argv[1]) if len(sys.argv) > 1 else SECONDS)
    if not passed:
        return {"decision": "block", "reason": "The fast check failed. Repair the cause, not the check, and do not commit "
                                               "or push a broken build.\n" + output[-4000:]}
    marker.write_text(tree)
    return {}


if sys.platform.startswith("linux"):
    event = {}
    try:
        event = json.load(sys.stdin)
        result = answer(event)
    except Exception as error:  # A hook that crashes would let the agent stop.
        text = f"The fast check could not run: {error!r} {getattr(error, 'stderr', None) or ''}\n"
        # The agent cannot repair this, so it is sent back once and may then report it.
        result = ({"systemMessage": text} if event.get("stop_hook_active") else
                  {"decision": "block", "reason": text + "Report this; do not work around it."})
    if result:
        print(json.dumps(result))
