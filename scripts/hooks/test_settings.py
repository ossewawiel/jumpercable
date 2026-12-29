"""Starts the guard and the start hook as .claude/settings.json does, and finds the script of every hook. Usage: python3 scripts/hooks/test_settings.py

A hook with "args" starts without a shell. Windows then finds the bash of WSL, which loses the backslashes of the path and
ends with 127, and Claude Code goes on without the hook.
"""
import json
import os
import pathlib
import shlex
import subprocess
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
SETTINGS = json.loads((ROOT / ".claude/settings.json").read_text(encoding="utf-8"))
HOOKS = [(event, hook) for event, groups in SETTINGS["hooks"].items() for group in groups for hook in group["hooks"]]


def shell():
    """The shell that Claude Code takes: sh, and Git Bash on Windows. In PowerShell, "bash" would be the one of WSL."""
    if os.name != "nt":
        return "sh"
    core = subprocess.run(["git", "--exec-path"], capture_output=True, text=True, check=True).stdout.strip()
    return str(pathlib.Path(core).parents[2] / "bin/bash.exe")


class Settings(unittest.TestCase):
    def run_hook(self, hook, event):
        return subprocess.run([shell(), "-c", hook["command"]], input=json.dumps(event), text=True,
                              capture_output=True, env={**os.environ, "CLAUDE_PROJECT_DIR": str(ROOT), "CLAUDE_CODE_REMOTE": ""})

    def test_every_hook_starts_in_a_shell(self):
        self.assertTrue(HOOKS)
        for event, hook in HOOKS:
            self.assertNotIn("args", hook, event)

    def test_every_script_is_there(self):
        for event, hook in HOOKS:
            _, script, *names = shlex.split(hook["command"].replace("${CLAUDE_PROJECT_DIR}", ROOT.as_posix()))
            for path in (pathlib.Path(script), *(pathlib.Path(script).with_name(name) for name in names)):
                self.assertTrue(path.is_file(), f"{event}: {path}")

    def test_the_guard_refuses_a_file_that_nobody_may_change(self):
        guards = [hook for _, hook in HOOKS if "guard_paths.py" in hook["command"]]
        self.assertEqual(1, len(guards))
        for name, code in (("features.json", 2), ("libs/any.cpp", 0)):
            done = self.run_hook(guards[0], {"cwd": str(ROOT), "tool_input": {"file_path": str(ROOT / name)}})
            self.assertEqual(code, done.returncode, done.stderr)

    def test_the_start_hook_is_found(self):
        for event, hook in HOOKS:
            if event == "SessionStart":
                self.assertEqual(0, self.run_hook(hook, {}).returncode)


if __name__ == "__main__":
    unittest.main()
