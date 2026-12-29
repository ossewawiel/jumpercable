"""Shows compare.py good and faulty ports, made by changing the stored answers. Needs no Docker.

    python tests/acceptance/test_compare.py
"""
import contextlib
import copy
import io
import json
import unittest

import compare
import harness
from record import SPEC

ORIGINAL = compare.stored_answers()


def good_port():
    """Spring's answers, with the standard format where WEB-05 is stricter."""
    port = copy.deepcopy(ORIGINAL)
    for case in SPEC["stricter"]["cases"]:
        answer = port[case]
        title = compare.http.HTTPStatus(answer["status"]).phrase
        answer["headers"] = [["Content-Type", "application/problem+json"], ["X-Correlation-Id", "<uuid>"]]
        answer["body"] = json.dumps({"title": title, "status": answer["status"]})
    port["employee-method-trace"]["headers"].append(["Allow", "POST"])
    return port


def change_body(port, case, **members):
    port[case]["body"] = json.dumps({**json.loads(port[case]["body"]), **members})


def drop_header(answer, name):
    answer["headers"] = [pair for pair in answer["headers"] if pair[0].lower() != name]


class Port(unittest.TestCase):
    def setUp(self):
        self.port = good_port()

    def blamed(self, case):
        found = compare.compare(ORIGINAL, self.port)
        self.assertEqual([case], list(found))
        return found[case][0]

    def test_good_port_passes(self):
        self.assertEqual({}, compare.compare(ORIGINAL, self.port))

    def test_free_choices_pass(self):
        for answer in self.port.values():
            if ["Content-Type", "application/problem+json"] in answer["headers"] and answer["body"]:
                members = json.loads(answer["body"])
                answer["body"] = json.dumps(dict(reversed(members.items())))
        change_body(self.port, "route-root", detail="There is nothing at /.")
        change_body(self.port, "route-double-slash", detail="No route for /api/v1/summary.")
        change_body(self.port, "events-malformed-json", detail="This is not JSON. Update the body and try again.")
        change_body(self.port, "events-database-refuses", instance="/api/v1/events", detail="Internal Server Error")
        change_body(self.port, "employee-media-type-text", detail="This route does not read text/plain.")
        self.port["metric-received"]["body"] = self.port["metric-received"]["body"].replace(".0}", "}")
        self.assertEqual({}, compare.compare(ORIGINAL, self.port))

    def test_leaks_are_reported(self):
        for case in ("lost-database-summary", "events-malformed-json"):
            for leak in ('connection to server at "db" (172.20.0.2), port 5432 failed', "/app/src/pool.h:42",
                         "C:\\build\\db\\pool.ixx line 4", 'relation "employee" does not exist', "std::bad_alloc",
                         "INSERT INTO punch_event", "in jumper.db.Pool", "at main.cxx:42",
                         "could not connect to localhost:5432"):
                with self.subTest(case=case, leak=leak):
                    self.port = good_port()
                    change_body(self.port, case, detail=leak)
                    self.assertEqual(["WEB-05"], self.blamed(case))

    def test_database_text_and_extra_members_in_a_server_error(self):
        for members in ({"detail": 'invalid byte sequence for encoding "UTF8": 0x00'}, {"cause": "x"}, {"status": 400},
                        {"instance": "/app/src/pool.h:42"},
                        {"title": "Oops"}):
            with self.subTest(members=members):
                self.port = good_port()
                change_body(self.port, "events-database-refuses", **members)
                self.assertEqual(["WEB-05"], self.blamed("events-database-refuses"))

    def test_wrong_status_blames_the_behaviour(self):
        self.port["employee-media-type-text"]["status"] = 400
        self.assertEqual(["WEB-06"], self.blamed("employee-media-type-text"))

    def test_wrong_format_blames_the_format(self):
        drop_header(self.port["employee-method-get"], "content-type")
        self.assertEqual(["WEB-05"], self.blamed("employee-method-get"))

    def test_wrong_success_blames_the_behaviour(self):
        self.port["route-trailing-slash"] = copy.deepcopy(ORIGINAL["summary-all"])
        self.assertEqual(["WEB-03"], self.blamed("route-trailing-slash"))

    def test_extra_header_blames_no_contract(self):
        for answer in self.port.values():
            answer["headers"].append(["Server", "port"])
        found = compare.compare(ORIGINAL, self.port)
        self.assertEqual({("timewarp",)}, {tuple(contracts) for contracts, _ in found.values()})

    def test_a_leak_in_a_header_of_an_error_is_reported(self):
        planted = "SELECT * FROM employee at /src/db/pool.cpp"
        for case, name, blamed in (("events-malformed-json", "X-Error", ["WEB-05"]),
                                   ("route-unknown", "X-Error", ["WEB-05"]),
                                   ("employee-field-blank", "X-Error", ["WEB-05"]),  # A case that names no contract
                                   ("lost-database-summary", "X-Correlation-Id", ["WEB-05"]),
                                   ("history-escaped-slash", "X-Correlation-Id", ["WEB-05"]),
                                   ("employee-method-get", "Allow", ["WEB-05", "WEB-06"])):
            with self.subTest(case=case, name=name):
                self.port = good_port()
                self.port[case]["headers"].append([name, planted])
                self.assertEqual(blamed, self.blamed(case))
                self.assertIn("WEB-05", self.broken())
        for leak in ("db.internal:5432", "jumper::db::Pool", "at 172.20.0.2", "jumper.db.Pool/1.0", "select 1 from employee",
                     "port/1.0 (/src/db/pool.cpp)", "port/1.0 (172.20.0.2)", "port/1.0 (db:5432)",
                     "port/1.0 (select id from employee)", "port/1.0 (insert into punch_event)", "pool.cpp/42", "port/1.0 Pool.java/118",
                     "port/172.20.0.2"):
            with self.subTest(leak=leak):
                self.port = good_port()
                self.port["events-malformed-json"]["headers"].append(["Server", leak])
                self.assertEqual(["WEB-05"], self.blamed("events-malformed-json"))

    def test_a_leak_beside_a_wrong_status_is_reported(self):
        self.port["summary-all"].update(status=500, headers=[["Content-Type", "text/plain; at=/src/db/pool.cpp"]])
        self.assertIn("WEB-05", self.blamed("summary-all"))

    def test_a_harmless_extra_header_is_no_leak(self):
        for name, value in (("Server", "port/1.2.3 json/4.5.6"), ("Server", "Port/0.1.0 (Linux)"),
                            ("Server", "Boost.Beast/1.86.0"), ("Server", "port/1.9.1-beta"), ("Server", "nginx/1.28.0 (Ubuntu) OpenSSL/3.0.13"), ("Content-Location", "/api/v1/events"),
                            ("Cache-Control", "no-store, max-age=0"), ("Retry-After", "5")):
            with self.subTest(name=name):
                self.port = good_port()
                self.port["events-malformed-json"]["headers"].append([name, value])
                self.assertEqual(["timewarp"], self.blamed("events-malformed-json"))
                self.assertEqual([], self.broken())
        self.port = good_port()
        self.port["summary-all"]["headers"].append(["X-Source", "/src/db/pool.cpp"])  # WEB-05 is about errors.
        self.assertEqual(["timewarp"], self.blamed("summary-all"))

    def test_very_deep_body_is_only_a_difference(self):
        self.port["limit-nesting-over"]["body"] = "[" * 200000
        self.assertEqual(["WEB-05"], self.blamed("limit-nesting-over"))

    def test_missing_allow(self):
        drop_header(self.port["employee-method-get"], "allow")
        self.assertEqual(["WEB-06"], self.blamed("employee-method-get"))

    def test_created_must_be_201(self):
        self.port["employee-create-1"]["status"] = 200
        self.assertEqual(["timewarp"], self.blamed("employee-create-1"))

    def test_text_of_timewarp_is_binding(self):
        change_body(self.port, "events-object-for-array", detail="Not an array")
        self.assertEqual(["WEB-05"], self.blamed("events-object-for-array"))

    def test_number_form_of_timewarp_is_binding(self):
        self.port["summary-all"]["body"] = self.port["summary-all"]["body"].replace('"payableHours":8.0', '"payableHours":8')
        self.assertEqual(["timewarp"], self.blamed("summary-all"))

    def test_missing_correlation_id_blames_timewarp_only(self):
        for answer in self.port.values():
            drop_header(answer, "x-correlation-id")
        blamed = {contract for contracts, _ in compare.compare(ORIGINAL, self.port).values() for contract in contracts}
        self.assertEqual({"timewarp"}, blamed)

    def broken(self):
        with contextlib.redirect_stdout(io.StringIO()):
            held = compare.report(compare.compare(ORIGINAL, self.port))
        self.assertLess(5, len(held))
        return sorted(contract for contract, holds in held.items() if not holds)

    def test_the_result_of_a_good_port(self):
        self.port["employee-create-1"]["headers"].append(["Server", "ours"])  # Against no contract
        self.assertEqual([], self.broken())

    def test_a_wrong_status_does_not_prove_the_format(self):
        self.port["employee-malformed-json"].update(status=500, headers=[["Content-Type", "text/html"]], body="select 1")
        self.assertEqual(["WEB-04", "WEB-05"], self.broken())


class Result(unittest.TestCase):
    def test_a_difference_breaks_every_contract_of_its_scenario(self):
        judge = harness.Judge("lifecycle.py", "probe", {}, "")
        with contextlib.redirect_stdout(io.StringIO()):
            good, bad = judge.report({}), judge.report({"stop-when-idle": ({}, {"stop": 1})})
        self.assertTrue(all(good.values()))
        self.assertEqual({"APP-02", "CTR-06"}, {contract for contract, holds in bad.items() if not holds})


if __name__ == "__main__":
    unittest.main()
