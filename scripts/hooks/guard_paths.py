"""Stops an agent role from editing files that judge its own work (BD-02, BD-03).

This covers the edit tools. A shell command can still write a file, so the pull request check on GitHub is the
gate that always holds.
"""
import fnmatch
import json
import os
import pathlib
import sys

JUDGES = ["docs/spec/*", "docs/adr/*", "tests/acceptance/*", ".github/*", ".claude/*", "cmake/*", "scripts/*",
          "tools/*", "CMakePresets.json", ".clang-*", "AGENTS.md", "CLAUDE.md"]
EVERYONE = ["docs/brief.original.md", "features.json"]
ROLES = {
    "implementer": JUDGES + ["libs/*/include/*"],
    "architect": ["tests/acceptance/*", ".github/*", ".claude/*", "scripts/*", "libs/*/src/*"],
    "oracle-author": ["libs/*", ".github/*", ".claude/*", "scripts/*", "docs/spec/*", "docs/adr/*"],
}


def main() -> int:
    event = json.load(sys.stdin)
    tool_input = event["tool_input"]
    target = tool_input.get("file_path") or tool_input.get("notebook_path")
    if not target:
        return 0
    path = pathlib.Path(event.get("cwd", "."), target).resolve()
    # The nearest folder with a .git entry is the project, also inside a worktree.
    root = next((p for p in path.parents if (p / ".git").exists()), None)
    ours = pathlib.Path(os.environ.get("CLAUDE_PROJECT_DIR", ".")).resolve()
    if root is None or not (root == ours or (root / "docs/spec/README.md").exists()):
        return 0
    name = path.relative_to(root).as_posix()
    role = event.get("agent_type", "")
    for pattern in EVERYONE + ROLES.get(role, []):
        if fnmatch.fnmatch(name, pattern):
            who = f"The role '{role}'" if pattern not in EVERYONE else "An agent"
            print(f"{who} may not change {name}. If it is wrong, say so in the issue and stop.", file=sys.stderr)
            return 2
    return 0


try:
    sys.exit(main())
except (ValueError, KeyError, TypeError, OSError) as error:
    print(f"guard_paths could not read its input: {error!r}", file=sys.stderr)
    sys.exit(2)
