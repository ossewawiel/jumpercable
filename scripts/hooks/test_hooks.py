"""Tests the stop hook on Linux with a stand-in for the check. Usage: python3 scripts/hooks/test_hooks.py"""
import json
import os
import pathlib
import subprocess
import sys
import tempfile
import unittest

HOOKS = pathlib.Path(__file__).resolve().parent


class StopHook(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = pathlib.Path(folder.name, "project")
        self.runs = pathlib.Path(folder.name, "runs")
        tools = pathlib.Path(folder.name, "tools")
        tools.mkdir()
        for name in ("g++", "ninja"):
            (tools / name).write_text("#!/bin/sh\necho 14\n")
            (tools / name).chmod(0o755)
        self.compiler = tools / "g++"
        self.path = f"{tools}{os.pathsep}{os.environ['PATH']}"
        (self.root / "libs").mkdir(parents=True)
        (self.root / "scripts").mkdir()
        self.git("init", "-q")
        self.check("exit 0")
        self.commit()
        self.git("update-ref", "refs/remotes/origin/main", "HEAD")

    def git(self, *arguments):
        subprocess.run(["git", "-c", "user.name=test", "-c", "user.email=test@example.invalid", *arguments],
                       cwd=self.root, check=True)

    def commit(self):
        self.git("add", "-A")
        self.git("commit", "-q", "-m", "test")

    def check(self, ending):
        (self.root / "scripts/check.sh").write_text(f"echo run >>'{self.runs}'\n{ending}\n")

    def change(self):
        (self.root / "libs/a.cpp").write_text("#include <missing.hpp>\n")

    def stop(self, text=None, project="", **event):
        done = subprocess.run(["bash", str(HOOKS / "run.sh"), "fast_check.py", "2"], capture_output=True, text=True,
                              input=text or json.dumps({"cwd": str(self.root), **event}),
                              env={**os.environ, "PATH": self.path, "CLAUDE_PROJECT_DIR": project})
        self.assertEqual(0, done.returncode, done.stderr)
        return json.loads(done.stdout) if done.stdout.strip() else None

    def fail_with_a_missing_header(self):
        self.check("echo 'a.cpp:1: missing.hpp: No such file or directory' >&2; exit 1")

    def test_a_missing_header_sends_the_agent_back(self):
        self.fail_with_a_missing_header()
        self.change()
        answer = self.stop()
        self.assertEqual("block", answer["decision"])
        self.assertIn("missing.hpp: No such file", answer["reason"])

    def test_a_commit_does_not_hide_a_broken_build(self):
        self.fail_with_a_missing_header()
        self.change()
        self.commit()
        self.assertEqual("block", self.stop()["decision"])

    def test_no_change_means_no_check(self):
        self.assertIsNone(self.stop())
        self.assertFalse(self.runs.exists())

    def test_the_same_files_are_checked_once(self):
        self.change()
        self.assertIsNone(self.stop())
        self.commit()
        self.assertIsNone(self.stop())
        self.assertEqual("run\n", self.runs.read_text())
        (self.root / "libs/a.cpp").write_text("int changed;\n")
        self.stop()
        self.assertEqual("run\nrun\n", self.runs.read_text())

    def test_the_agent_is_sent_back_once(self):
        self.fail_with_a_missing_header()
        self.change()
        self.assertNotIn("decision", self.stop(stop_hook_active=True))

    def test_a_repair_that_was_not_checked_is_mentioned(self):
        self.fail_with_a_missing_header()
        self.change()
        self.assertIn("has not passed", self.stop(stop_hook_active=True)["systemMessage"])
        self.assertEqual("block", self.stop()["decision"])
        self.check("exit 0")
        self.assertIsNone(self.stop())
        self.assertIsNone(self.stop(stop_hook_active=True))

    def test_a_hook_that_breaks_does_not_let_the_agent_stop(self):
        self.assertEqual("block", self.stop(text="not json")["decision"])

    def test_leaving_the_project_folder_does_not_skip_the_check(self):
        self.fail_with_a_missing_header()
        self.change()
        outside = str(self.root.parent)
        self.assertIn("missing.hpp", self.stop(cwd=outside, project=str(self.root))["reason"])
        self.assertIn("could not run", self.stop(cwd=outside)["reason"])

    def test_another_repository_does_not_skip_the_check(self):
        self.fail_with_a_missing_header()
        self.change()
        other = self.root.parent / "other"
        other.mkdir()
        subprocess.run(["git", "init", "-q"], cwd=other, check=True)
        self.assertIn("missing.hpp", self.stop(cwd=str(other), project=str(self.root))["reason"])

    def test_a_worktree_is_checked_itself(self):
        tree = self.root.parent / "tree"
        self.git("worktree", "add", "-q", str(tree))
        (tree / "scripts/check.sh").write_text("echo in the worktree; exit 1\n")
        self.assertIn("in the worktree", self.stop(cwd=str(tree), project=str(self.root))["reason"])
        self.assertIsNone(self.stop(project=str(self.root)))

    def test_a_clone_without_main_is_checked(self):
        self.fail_with_a_missing_header()
        self.change()
        self.commit()
        self.git("update-ref", "-d", "refs/remotes/origin/main")
        self.assertEqual("block", self.stop()["decision"])

    def test_a_git_failure_is_not_a_pass(self):
        self.change()
        subprocess.run(["git", "init", "-q", str(self.root / "libs/empty")], check=True)  # "git add" refuses this.
        self.assertIn("could not run", self.stop()["reason"])
        again = self.stop(stop_hook_active=True)
        self.assertNotIn("decision", again)
        self.assertIn("could not run", again["systemMessage"])

    def test_the_staging_area_stays_as_it_was(self):
        self.change()
        self.git("add", "libs/a.cpp")
        (self.root / "libs/b.cpp").write_text("int b;\n")
        (self.root / "notes.md").write_text("words\n")
        self.git("add", "notes.md")
        before = subprocess.run(["git", "status", "--porcelain"], cwd=self.root, capture_output=True, text=True).stdout
        self.assertIsNone(self.stop())
        after = subprocess.run(["git", "status", "--porcelain"], cwd=self.root, capture_output=True, text=True).stdout
        self.assertEqual(before, after)

    def test_the_git_folder_as_current_folder_does_not_break_the_hook(self):
        self.change()
        self.assertIsNone(self.stop(cwd=str(self.root / ".git"), project=str(self.root)))

    def test_a_failed_check_never_counts_as_passed(self):
        self.fail_with_a_missing_header()
        self.change()
        self.assertEqual("block", self.stop()["decision"])
        self.assertEqual("block", self.stop()["decision"])

    def test_documents_do_not_start_the_check_again(self):
        self.change()
        self.stop()
        (self.root / "notes.md").write_text("words\n")
        self.assertIsNone(self.stop())
        self.assertEqual("run\n", self.runs.read_text())

    def test_a_check_that_hangs_sends_the_agent_back(self):
        self.check("sleep 60 & sleep 60")
        self.change()
        self.assertIn("did not finish", self.stop()["reason"])
        self.assertIn("did not finish", self.stop()["reason"])

    def test_an_old_compiler_uses_the_lane(self):
        self.compiler.write_text("#!/bin/sh\necho 13\n")
        (self.root / "scripts/lane.sh").write_text('echo "lane $*"; exit 1\n')
        self.assertIn("lane gcc-15 bash scripts/check.sh fast", self.stop()["reason"])


if __name__ == "__main__":
    if not sys.platform.startswith("linux"):
        sys.exit("The stop hook only works on Linux, so run this in a lane or on GitHub.")
    unittest.main()
