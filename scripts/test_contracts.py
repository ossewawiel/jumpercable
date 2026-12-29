"""Shows contracts.py good and faulty projects. Needs no Docker. Without git, the tests of --base are skipped.

    python scripts/test_contracts.py
"""
import contextlib
import io
import json
import pathlib
import shutil
import subprocess
import tempfile
import unittest
import unittest.mock

import contracts

COMPARE, LIFECYCLE, DATABASE = "compare.json", "lifecycle.json", "database.json"
SHARED, SCRIPT = "shared.py", '"""A judge."""\nimport sys\n\nsys.exit(main())\n'
TABLE = {"compare.py": {"file": COMPARE, "tests": "cases"},
         "lifecycle.py": {"file": LIFECYCLE, "tests": "scenarios", "uses": [SHARED]},
         "database.py": {"file": DATABASE, "tests": "scenarios"}}


SCENARIOS = [{"id": "three", "contracts": ["AAA-01", "AAA-02"], "steps": ["stop"]}, {"id": "four", "contracts": ["AAA-03"]}]


def project(**changes):
    """AAA-01 has two judges, AAA-02 one, AAA-03 one with a gap, AAA-04 none. AAA-05 is for a later release."""
    files = {
        contracts.CONTRACTS: "".join(f"| AAA-0{n} | Words. | S |\n" for n in range(1, 6)),
        contracts.PROGRAMME: "**Contracts in 0.1:**\nAAA-01, AAA-02, AAA-03, AAA-04\n**Contracts left out:**\nAAA-05\n",
        COMPARE: json.dumps({"cases": [{"id": "one", "contracts": ["AAA-01"]}, {"id": "two", "contracts": []}]}),
        LIFECYCLE: json.dumps({"scenarios": SCENARIOS, "stricter": [], "not_judged": {"AAA-03": "A part."}}),
        SHARED: "",
        DATABASE: json.dumps({"scenarios": []}),
        contracts.SCORE: "{}",
        contracts.JUDGES: json.dumps(TABLE),
        **{contracts.script(judge): SCRIPT for judge in TABLE},
    }
    files.update({getattr(contracts, name, None) or globals()[name]: text for name, text in changes.items()})
    return files.get


def changed(read, **files):
    """The same project with other content in some files. The names are those of project()."""
    files = {globals().get(name) or getattr(contracts, name): text for name, text in files.items()}
    return lambda path: files.get(path, read(path))


def with_script(judge, text):
    return lambda path: text if path == contracts.script(judge) else project()(path)


GOOD = {"compare.py": {"AAA-01": True},
        "lifecycle.py": {"AAA-01": True, "AAA-02": True, "AAA-03": True}}


class Check(unittest.TestCase):
    def test_a_sound_project_passes(self):
        self.assertEqual([], contracts.faults(project(), project()))

    def test_a_lost_test_fails(self):
        less = project(LIFECYCLE=json.dumps({"scenarios": [{"contracts": ["AAA-01"]}, {"contracts": ["AAA-03"]}]}))
        self.assertEqual(["AAA-02 lost its test in lifecycle.py"], contracts.faults(less, project()))

    def test_a_lost_judge_fails(self):
        lost = [f"AAA-0{n} lost its test in lifecycle.py" for n in (1, 2, 3)]
        self.assertEqual([f"lifecycle.py names {LIFECYCLE}, which is not there", *lost],
                         contracts.faults(project(LIFECYCLE=None), project()))
        table = {judge: where for judge, where in TABLE.items() if judge != "lifecycle.py"}
        self.assertEqual(lost, contracts.faults(project(JUDGES=json.dumps(table)), project()))
        self.assertEqual(["AAA-01 lost its test in compare.py", *lost], contracts.faults(project(JUDGES=None), project()))

    def test_a_deleted_judge_script_fails(self):
        deleted = with_script("lifecycle.py", None)
        lost = [f"AAA-0{n} lost its test in lifecycle.py" for n in (1, 2, 3)]
        self.assertEqual(["lifecycle.py is not there", *lost], contracts.faults(deleted, project()))
        self.assertEqual({"AAA-01"}, set(contracts.tested(deleted)[0]))

    def test_an_emptied_judge_script_fails(self):
        for text in ("", "\n", "# Nothing\n", '"""A judge."""\nimport sys\n', "def main():\n    return 0\n", "pass\n", "if (:\n"):
            with self.subTest(text=text):
                found = contracts.faults(with_script("lifecycle.py", text), project())
                self.assertEqual("lifecycle.py runs nothing", found[0])
                self.assertIn("AAA-02 lost its test in lifecycle.py", found)

    def test_a_wrong_entry_for_a_judge_fails(self):
        entry = TABLE["compare.py"]
        for wrong, expected in (({**entry, "tests": "case"}, f"compare.py names the list 'case', which is not in {COMPARE}"),
                                ({**entry, "tests": "not_judged"}, f"compare.py names the list 'not_judged', which is not in {COMPARE}"),
                                ({**entry, "file": "gone.json"}, "compare.py names gone.json, which is not there"),
                                ({**entry, "uses": ["gone.py"]}, "compare.py names gone.py, which is not there")):
            with self.subTest(expected=expected):
                now = project(JUDGES=json.dumps({**TABLE, "compare.py": wrong}),
                              COMPARE=json.dumps({**json.loads(project()(COMPARE)), "not_judged": {}}))
                self.assertEqual([expected], contracts.faults(now))

    def test_an_entry_of_another_form_fails(self):
        for wrong in ({"file": COMPARE, "test": "cases"}, {"tests": "cases"}, {"file": COMPARE, "tests": "cases", "use": []},
                      {"file": COMPARE, "tests": "cases", "uses": "harness.py"}, {"file": COMPARE, "tests": ["cases"]}, "cases"):
            with self.subTest(wrong=wrong):
                now = project(JUDGES=json.dumps({**TABLE, "compare.py": wrong}))
                self.assertIn(f"the entry of compare.py in {contracts.JUDGES} needs file and tests, and may have a list uses",
                              contracts.faults(now, project()))
                contracts.weaker(now, project())

    def test_a_reviewer_sees_that_a_wrong_entry_in_the_base_was_not_compared(self):
        base = project(JUDGES=json.dumps({**TABLE, "compare.py": {**TABLE["compare.py"], "why": "x"}}))
        self.assertIn(f"the base has a wrong entry for compare.py in {contracts.JUDGES}, so its tests were not compared",
                      contracts.weaker(project(COMPARE='{"cases": []}'), base))

    def test_one_of_two_judges_lost_fails(self):
        self.assertEqual(["AAA-01 lost its test in compare.py"], contracts.faults(project(COMPARE='{"cases": []}'), project()))

    def test_a_moved_list_of_tests_is_still_compared(self):
        def moved(path):
            table = {**TABLE, "lifecycle.py": {**TABLE["lifecycle.py"], "file": "new.json"}}
            return {contracts.JUDGES: json.dumps(table), LIFECYCLE: None, "new.json": new}.get(path, project()(path))
        new = project()(LIFECYCLE)
        self.assertEqual([], contracts.faults(moved, project()))
        new = json.dumps({"scenarios": [{"contracts": ["AAA-01", "AAA-02"]}]})
        self.assertEqual(["AAA-03 lost its test in lifecycle.py"], contracts.faults(moved, project()))

    def test_a_reviewer_sees_fewer_tests_and_a_removed_gap(self):
        self.assertEqual([], contracts.weaker(project(), project()))
        self.assertIn("no test was compared", contracts.weaker(project(), project(JUDGES=None))[0])
        tests = [{"id": "a", "contracts": ["AAA-01", "AAA-02"]}, {"id": "b", "contracts": ["AAA-02", "AAA-03"]}]
        before = project(LIFECYCLE=json.dumps({"scenarios": tests, "not_judged": {"AAA-03": "A part."}}))
        now = project(LIFECYCLE=json.dumps({"scenarios": [{"id": "c", "contracts": ["AAA-01"]}, tests[1]]}))
        self.assertEqual(["AAA-02 has 1 tests in lifecycle.py, and had 2", "AAA-03 no longer has the gap: A part.",
                          "lifecycle.py lost its test a"], contracts.weaker(now, before))

    def test_a_reviewer_sees_a_changed_test(self):
        def with_tests(*tests):
            return changed(project(), LIFECYCLE=json.dumps({**json.loads(project()(LIFECYCLE)), "scenarios": tests}))
        three, four = SCENARIOS
        for now, expected in ((with_tests({**three, "steps": []}, four), "the test three in lifecycle.py changed"),
                              (with_tests({**three, "why": "Swapped"}, four), "the test three in lifecycle.py changed"),
                              (with_tests(three, three, four), "the test three in lifecycle.py changed"),
                              (with_tests({**three, "id": "five"}, four), "lifecycle.py lost its test three"),
                              (with_tests(four, three), "the tests in lifecycle.py have another order")):
            with self.subTest(expected=expected):
                self.assertEqual([], contracts.faults(now, project()))
                self.assertEqual([expected], contracts.weaker(now, project()))
        self.assertEqual([], contracts.weaker(with_tests({"id": "new", "contracts": ["AAA-01"]}, three, four), project()))

    def test_a_reviewer_sees_a_changed_judge(self):
        rules = json.dumps({**json.loads(project()(LIFECYCLE)), "stricter": ["A rule"]})
        fewer = {**TABLE, "lifecycle.py": {"file": LIFECYCLE, "tests": "scenarios"}}
        for now, expected in ((with_script("lifecycle.py", "sys.exit(0)\n"), [contracts.script("lifecycle.py") + " changed"]),
                              (changed(project(), SHARED="x = 1\n"), [SHARED + " changed"]),
                              (changed(project(), LIFECYCLE=rules), [f"stricter in {LIFECYCLE} changed"]),
                              (project(JUDGES=json.dumps(fewer)), [f"the entry of lifecycle.py in {contracts.JUDGES} changed"]),
                              (changed(project(JUDGES=json.dumps(fewer)), SHARED="x = 1\n"),
                               [f"the entry of lifecycle.py in {contracts.JUDGES} changed", SHARED + " changed"])):
            with self.subTest(expected=expected):
                self.assertEqual([], contracts.faults(now, project()))
                self.assertEqual(expected, contracts.weaker(now, project()))

    def test_a_second_list_does_not_hide_an_emptied_one(self):
        tests = json.loads(project()(LIFECYCLE))
        for file, name in (({**tests, "decoy": SCENARIOS, "scenarios": SCENARIOS[:1]}, "scenarios"),
                           ({**tests, "scenarios": SCENARIOS, "decoy": SCENARIOS}, "decoy")):
            with self.subTest(name=name):
                table = {**TABLE, "lifecycle.py": {**TABLE["lifecycle.py"], "tests": "decoy"}}
                now = project(LIFECYCLE=json.dumps(file), JUDGES=json.dumps(table))
                self.assertIn(f"{name} in {LIFECYCLE} changed", contracts.weaker(now, project()))

    def test_a_reviewer_sees_a_contract_that_left(self):
        less = project(PROGRAMME="**Contracts in 0.1:** AAA-01, AAA-03, AAA-04 **Contracts left out:** AAA-02")
        self.assertEqual([], contracts.faults(less, project()))
        self.assertEqual([f"AAA-02 left the list of 0.1 in {contracts.PROGRAMME}"], contracts.weaker(less, project()))
        self.assertIn(f"AAA-02 left the list of 0.1 in {contracts.PROGRAMME}", contracts.weaker(less, project(JUDGES=None)))
        self.assertEqual([], contracts.weaker(project(), less))

    def test_every_file_of_the_judges_is_compared(self):
        """In this repository. A file that a judge needs, and that no entry names, could change without a word."""
        folder = contracts.ROOT / "tests/acceptance"
        there = {file.relative_to(contracts.ROOT).as_posix() for file in folder.rglob("*")
                 if file.suffix in (".py", ".json") and "reference" not in file.relative_to(folder).parts}
        named = {contracts.JUDGES}
        for judge, where in json.loads(contracts.here(contracts.JUDGES)).items():
            named |= {contracts.script(judge), where["file"], *where.get("uses", [])}
        self.assertEqual(set(), there - named)
        self.assertEqual([], contracts.broken(contracts.here))

    def test_leaving_the_release_does_not_hide_a_lost_test(self):
        less = project(LIFECYCLE=None, PROGRAMME="**Contracts in 0.1:** AAA-01 **Contracts left out:**")
        self.assertIn("AAA-02 lost its test in lifecycle.py", contracts.faults(less, project()))

    def test_a_new_test_passes(self):
        more = project(DATABASE=json.dumps({"scenarios": [{"contracts": ["AAA-04"]}]}))
        self.assertEqual([], contracts.faults(more, project()))

    def test_an_edited_score_fails(self):
        for score in ('{"AAA-01": true}', None):
            self.assertIn("was edited", contracts.faults(project(SCORE=score), project())[0])
        self.assertIn("was edited", contracts.faults(project(), project(SCORE=None))[0])

    def test_a_test_for_an_unknown_contract_fails(self):
        wrong = project(DATABASE=json.dumps({"scenarios": [{"contracts": ["AAA-99"]}]}))
        self.assertEqual([f"AAA-99 is not in {contracts.CONTRACTS}"], contracts.faults(wrong))


class Score(unittest.TestCase):
    def proven(self, results, now=project()):
        score = contracts.score(now, results)
        self.assertEqual(["AAA-01", "AAA-02", "AAA-03", "AAA-04"], list(score))
        return [contract for contract, proven in score.items() if proven]

    def test_everything_starts_as_false(self):
        self.assertEqual([], self.proven({}))

    def test_a_gap_and_a_missing_test_stay_false(self):
        self.assertEqual(["AAA-01", "AAA-02"], self.proven(GOOD))

    def test_a_result_without_a_test_proves_nothing(self):
        self.assertEqual([], self.proven({"database.py": {"AAA-04": True}}))

    def test_every_judge_must_agree(self):
        self.assertEqual(["AAA-02"], self.proven({**GOOD, "compare.py": {"AAA-01": False}}))

    def test_a_judge_that_did_not_run_proves_nothing(self):
        self.assertEqual(["AAA-02"], self.proven({"lifecycle.py": GOOD["lifecycle.py"]}))

    def test_only_true_counts(self):
        self.assertEqual(["AAA-01"], self.proven({**GOOD, "lifecycle.py": {"AAA-01": True, "AAA-02": "yes"}}))

    def test_results_are_read_and_a_strange_one_is_refused(self):
        with tempfile.TemporaryDirectory() as folder:
            file = pathlib.Path(folder, "one.json")
            file.write_text(json.dumps({"judge": "compare.py", "contracts": {"AAA-01": True}}), encoding="utf-8")
            self.assertEqual({"compare.py": {"AAA-01": True}}, contracts.results_of([file], TABLE))
            for files, known in (([file, file], TABLE), ([file], {})):
                with self.assertRaises(SystemExit):
                    contracts.results_of(files, known)


needs_git = unittest.skipUnless(shutil.which("git"), "there is no git here, such as in the clang-21 lane")


class Command(unittest.TestCase):
    """The command itself, on a project in a folder of its own and with a real git history."""

    def setUp(self):
        folder = tempfile.TemporaryDirectory(ignore_cleanup_errors=True)
        self.addCleanup(folder.cleanup)
        self.root = pathlib.Path(folder.name)
        there = unittest.mock.patch.object(contracts, "ROOT", self.root)
        there.start()
        self.addCleanup(there.stop)
        for path in (contracts.CONTRACTS, contracts.PROGRAMME, COMPARE, LIFECYCLE, DATABASE, SHARED, contracts.SCORE,
                     contracts.JUDGES, *map(contracts.script, TABLE)):
            self.write(path, project()(path))

    def commit(self):
        self.git("init", "-q")
        self.git("add", ".")
        self.git("commit", "-q", "-m", "A commit")

    def git(self, *command):
        subprocess.run(["git", "-c", "user.name=test", "-c", "user.email=test@localhost", "-c", "commit.gpgsign=false",
                        "-c", "core.autocrlf=false", *command], cwd=self.root, check=True, capture_output=True)

    def write(self, path, text):
        file = self.root / path
        file.parent.mkdir(parents=True, exist_ok=True)
        file.write_bytes(text.encode())

    def run_main(self, *arguments):
        """Returns the exit code, or the message that ended the program, and what it printed."""
        printed = io.StringIO()
        with unittest.mock.patch("sys.argv", ["contracts.py", *arguments]), contextlib.redirect_stdout(printed):
            try:
                code = contracts.main()
            except SystemExit as stop:
                code = stop.code
        return code, printed.getvalue()

    @needs_git
    def test_a_sound_project_ends_with_0(self):
        self.commit()
        for arguments in ((), ("--base", "HEAD")):
            code, printed = self.run_main(*arguments)
            self.assertEqual(0, code)
            self.assertIn("4 contracts in 0.1: 2 tested, 1 partly tested, 1 without a test", printed)
            self.assertNotRegex(printed, "LOOK|FAILED")

    @needs_git
    def test_a_fault_ends_with_1(self):
        self.commit()
        self.write(contracts.SCORE, '{"AAA-01": true}')
        self.assertEqual(0, self.run_main()[0])
        code, printed = self.run_main("--base", "HEAD")
        self.assertEqual(1, code)
        self.assertIn(f"FAILED {contracts.SCORE} was edited", printed)

    @needs_git
    def test_what_a_reviewer_must_see_is_printed_and_passes(self):
        self.commit()
        self.write(contracts.script("lifecycle.py"), "sys.exit(0)\n")
        code, printed = self.run_main("--base", "HEAD")
        self.assertEqual(0, code)
        self.assertIn(f"LOOK   {contracts.script('lifecycle.py')} changed", printed)

    def test_the_score_is_printed(self):
        result = self.root / "result.json"
        result.write_text(json.dumps({"judge": "lifecycle.py", "contracts": GOOD["lifecycle.py"]}), encoding="utf-8")
        code, printed = self.run_main("--score", str(result))
        self.assertEqual(0, code)
        self.assertEqual({"AAA-01": False, "AAA-02": True, "AAA-03": False, "AAA-04": False}, json.loads(printed))

    def test_no_score_without_every_judge(self):
        """Without lifecycle.py, a perfect result from compare.py alone would prove AAA-01."""
        result = self.root / "result.json"
        result.write_text(json.dumps({"judge": "compare.py", "contracts": GOOD["compare.py"]}), encoding="utf-8")
        script = contracts.script("lifecycle.py")
        self.write(script, "# Nothing\n")
        for expected in ("lifecycle.py runs nothing", "lifecycle.py is not there"):
            code, printed = self.run_main("--score", str(result))
            self.assertIn(expected, str(code))
            self.assertEqual("", printed)
            (self.root / script).unlink(missing_ok=True)

    @needs_git
    def test_a_commit_is_read_as_it_was(self):
        self.commit()
        self.write(COMPARE, "one\r\ntwo\r\n")
        self.commit()
        self.write(COMPARE, "three")
        self.assertEqual("one\ntwo\n", contracts.at("HEAD")(COMPARE))
        self.assertEqual(project()(COMPARE), contracts.at("HEAD~1")(COMPARE))
        self.assertIsNone(contracts.at("HEAD")("gone.json"))
        with self.assertRaises(subprocess.CalledProcessError):
            contracts.at("no-such-commit")


if __name__ == "__main__":
    unittest.main()
