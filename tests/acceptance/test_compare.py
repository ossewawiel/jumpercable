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


def problem(status, members, correlation=True, content_type="application/problem+json"):
    kept = [["X-Correlation-Id", "<uuid>"]] if correlation else []
    return {"status": status, "headers": [*kept, ["Content-Type", content_type]], "body": json.dumps(members)}


BAD = {"status": 400, "title": "Bad Request", "detail": "Bad Request"}
POSTED = {**BAD, "instance": "/api/v1/employees"}
SENT = {**BAD, "instance": "/api/v1/events"}
REFUSED = [{"field": "name", "rule": "text"}]
EMPLOYEE = '{"employeeId":"E-025","name":"Not Shown","defaultSiteId":"ZA-JHB-01"}'


def created(body=EMPLOYEE, status=201):
    return {"status": status, "headers": [["X-Correlation-Id", "<uuid>"], ["Content-Type", "application/json"]], "body": body}


# Written from D-66, section 4, and the comments of web.hpp, http.hpp and json.hpp, and not read from requests.json.
STRICTER = {
    "route-path-parameter": problem(400, BAD, correlation=False),  # The server refuses the target, so no middleware runs.
    "events-database-refuses": problem(400, SENT),
    "employee-object-for-text": problem(400, {**POSTED, "errors": REFUSED}),
    "employee-new-accept-xml-again": created(),
}
# Each is close to one of the two right answers: (what is wrong, the answer, the contracts that are blamed).
WRONG = {
    "route-path-parameter": [
        ("another status", problem(404, {**BAD, "status": 404, "title": "Not Found"}, correlation=False),
         ["WEB-03", "timewarp"]),
        ("an older format", problem(400, BAD, correlation=False, content_type="application/json"), ["WEB-05"]),
        ("no body", {**problem(400, BAD, correlation=False), "body": ""}, ["WEB-05"]),
        ("no detail", problem(400, {"status": 400, "title": "Bad Request"}, correlation=False), ["WEB-05"]),
        ("a leak", problem(400, {**BAD, "detail": "refused at /app/src/target.cpp:42"}, correlation=False), ["WEB-05"]),
        ("the path of a target that was refused", problem(400, {**BAD, "instance": "/api/v1/summary;v=1"}, correlation=False),
         ["WEB-05"]),
        ("another status in the body", problem(400, {**BAD, "status": 200}, correlation=False), ["WEB-05"]),
        ("errors for a path", problem(400, {**BAD, "errors": REFUSED}, correlation=False), ["WEB-05"]),
        ("a middleware ran", problem(400, BAD), ["timewarp"]),
        ("the refusal with the status of the original", problem(200, BAD, correlation=False), ["WEB-03", "timewarp"]),
        ("the answer of the original with the refusal's status", {**ORIGINAL["route-path-parameter"], "status": 400},
         ["WEB-05", "timewarp"]),
    ],
    "events-database-refuses": [
        ("another status", problem(422, {**SENT, "status": 422, "title": "Unprocessable Entity"}), ["WEB-05"]),
        ("the older format of the original", ORIGINAL["events-database-refuses"], ["WEB-05"]),
        ("the older format, with 400", problem(400, SENT, content_type="application/json"), ["WEB-05"]),
        ("400 around the body of the 500", problem(400, {**SENT, "status": 500, "title": "Internal Server Error"}), ["WEB-05"]),
        ("500 around the body of the 400", problem(500, SENT), ["WEB-05"]),
        ("the 500 with words of its own", problem(500, {"status": 500, "title": "Internal Server Error", "detail": "Bad Request"}),
         ["WEB-05"]),
        ("a leak", problem(400, {**SENT, "detail": 'relation "punch_event" refused it'}), ["WEB-05"]),
        *(("the words of the database", problem(400, {**SENT, "detail": words}), ["WEB-05"]) for words in (
            'invalid byte sequence for encoding "UTF8": 0x00', "unsupported Unicode escape sequence (SQLSTATE 22P05)",
            "PSQLException: the text was refused")),
        ("no instance", problem(400, BAD), ["WEB-05"]),
        ("an entry for a text that is no JSON", problem(400, {**SENT, "errors": [{"field": "[0].employee_id", "rule": "text"}]}),
         ["WEB-05"]),
        ("no correlation id", problem(400, SENT, correlation=False), ["timewarp"]),
    ],
    "employee-object-for-text": [
        *((what, problem(400, {**POSTED, "errors": errors}), ["WEB-05"]) for what, errors in (
            ("no entry", []), ("null", None), ("an entry without its list", REFUSED[0]),
            ("another field", [{"field": "employeeId", "rule": "text"}]),
            ("the field as C++ writes it", [{"field": "NewEmployee::name", "rule": "text"}]),
            ("the member inside the value", [{"field": "name.first", "rule": "text"}]),
            ("another rule", [{"field": "name", "rule": "object"}]),
            ("no rule", [{"field": "name"}]),
            ("another name for the rule", [{"field": "name", "message": "text"}]),
            ("the value that was sent", [{"field": "name", "rule": "text", "value": {"first": "A"}}]),
            ("a field that was right", [*REFUSED, {"field": "defaultSiteId", "rule": "text"}]))),
        ("another name for the list", problem(400, {**POSTED, "violations": REFUSED}), ["WEB-05"]),
        ("a member of its own", problem(400, {**POSTED, "errors": REFUSED, "code": "JUMPER-JSON-0002"}), ["WEB-05"]),
        ("no detail", problem(400, {**{name: POSTED[name] for name in ("status", "title", "instance")}, "errors": REFUSED}),
         ["WEB-05"]),
        ("a leak", problem(400, {**POSTED, "errors": REFUSED, "detail": "no std::string"}), ["WEB-05"]),
        ("another status", problem(422, {**POSTED, "status": 422, "title": "Unprocessable Entity", "errors": REFUSED}), ["WEB-04"]),
        ("the older format", problem(400, {**POSTED, "errors": REFUSED}, content_type="application/json"), ["WEB-05"]),
    ],
    "employee-new-accept-xml-again": [
        ("another name", created(EMPLOYEE.replace("Not Shown", "Shown")), ["timewarp"]),
        ("another order of the members", created('{"name":"Not Shown","employeeId":"E-025","defaultSiteId":"ZA-JHB-01"}'), ["timewarp"]),
        ("no body", created(""), ["timewarp"]),
        ("another status", created(status=202), ["timewarp"]),
        ("another format", {**created(), "headers": [["X-Correlation-Id", "<uuid>"], ["Content-Type", "text/plain"]]}, ["timewarp"]),
        ("still refused", ORIGINAL["employee-new-accept-xml"], ["timewarp"]),
    ],
}


class StricterAnswers(unittest.TestCase):
    """Four cases have one more right answer, and the owner agreed to each (D-66, section 4)."""

    def with_answer(self, case, answer):
        port = good_port()
        port[case] = copy.deepcopy(answer)
        return compare.compare(ORIGINAL, port)

    def test_each_stricter_answer_passes(self):
        for case, answer in STRICTER.items():
            with self.subTest(case=case):
                self.assertEqual({}, self.with_answer(case, answer))
        self.assertEqual({}, compare.compare(ORIGINAL, {**good_port(), **copy.deepcopy(STRICTER)}))

    def test_the_answers_of_the_original_still_pass(self):
        for case in set(STRICTER) - set(SPEC["stricter"]["cases"]):
            with self.subTest(case=case):
                self.assertEqual({}, self.with_answer(case, ORIGINAL[case]))

    def test_a_port_uses_its_own_words(self):
        for case in set(STRICTER) - {"employee-new-accept-xml-again"}:
            with self.subTest(case=case):
                members = {**json.loads(STRICTER[case]["body"]), "detail": "The request holds something that is refused."}
                self.assertEqual({}, self.with_answer(case, {**STRICTER[case], "body": json.dumps(members)}))

    def test_a_wrong_answer_close_to_a_right_one_is_refused(self):
        self.assertEqual(set(STRICTER), set(WRONG))
        for case, answers in WRONG.items():
            for what, answer, blamed in answers:
                with self.subTest(case=case, what=what):
                    found = self.with_answer(case, answer)
                    self.assertEqual([case], list(found))
                    self.assertEqual(blamed, found[case][0])

    def test_created_counts_only_after_a_refusal(self):
        """Without the 406 before it, 201 says that one employee was created twice."""
        for first in (created(), {**ORIGINAL["employee-new-accept-xml"], "status": 500}):
            with self.subTest(status=first["status"]):
                port = {**good_port(), **copy.deepcopy(STRICTER), "employee-new-accept-xml": first}
                self.assertEqual({"employee-new-accept-xml", "employee-new-accept-xml-again"}, set(compare.compare(ORIGINAL, port)))

    def test_no_other_case_takes_such_an_answer(self):
        for case, answer in (("route-double-slash", STRICTER["route-path-parameter"]),
                             ("summary-all", STRICTER["route-path-parameter"]),
                             ("lost-database-summary", problem(400, {**BAD, "instance": "/api/v1/summary"})),
                             ("employee-array-body", STRICTER["employee-object-for-text"]),
                             ("employee-null-body", STRICTER["employee-object-for-text"]),
                             ("employee-number-for-text", STRICTER["employee-object-for-text"]),
                             ("employee-create-again", {**ORIGINAL["employee-create-again"], "status": 201})):
            with self.subTest(case=case):
                self.assertEqual([case], list(self.with_answer(case, answer)))

    def test_a_copy_of_the_original_has_no_second_answer(self):
        port = {**copy.deepcopy(ORIGINAL), **copy.deepcopy(STRICTER)}
        self.assertEqual(set(STRICTER), set(compare.compare(ORIGINAL, port, same_program=True)))

    def test_an_extra_header_does_not_change_which_answer_was_meant(self):
        for answer in (ORIGINAL["employee-object-for-text"], *STRICTER.values()):
            case = next((case for case, stricter in STRICTER.items() if stricter is answer), "employee-object-for-text")
            with self.subTest(case=case):
                found = self.with_answer(case, {**answer, "headers": [*answer["headers"], ["Server", "port"]]})
                self.assertEqual({case: ["timewarp"]}, {name: contracts for name, (contracts, _) in found.items()})

    def test_each_names_its_rule_and_the_reason(self):
        self.assertEqual(set(STRICTER), set(SPEC["stricter_answers"]["cases"]))
        for case, accepted in SPEC["stricter_answers"]["cases"].items():
            with self.subTest(case=case):
                self.assertTrue(accepted["rule"] and accepted["why"])


class Result(unittest.TestCase):
    def test_a_difference_breaks_every_contract_of_its_scenario(self):
        judge = harness.Judge("lifecycle.py", "probe", {}, "")
        with contextlib.redirect_stdout(io.StringIO()):
            good, bad = judge.report({}), judge.report({"stop-when-idle": ({}, {"stop": 1})})
        self.assertTrue(all(good.values()))
        self.assertEqual({"APP-02", "CTR-06"}, {contract for contract, holds in bad.items() if not holds})


if __name__ == "__main__":
    unittest.main()
