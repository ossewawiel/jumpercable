# D-36. Which error format must a port match?

Closed 2026-12-25.

- **The owner's words:** "Ok machine the standard formate as we specified", in answer to the lead's proposal below.
- **It means** Jumpercable is compared with the Spring original while Spring's own switch for `application/problem+json` is on
  (`spring.mvc.problemdetails.enabled`). Spring leaves this switch off by default and then sends an older JSON body, an HTML page or nothing.
- **Where Spring does not use the format even then, WEB-05 wins.** Jumpercable keeps Spring's status and sends
  `application/problem+json`. `tests/acceptance/timewarp/requests.json` lists each such case under `stricter`: 10 of 125 on 2026-12-25.
- **An application's own error bodies stay as they are.** timewarp writes `{"message": ...}` for its own checks, and its port does the same.
- **The lead's addition:** the `detail` text of a framework error is for people, so a port may use its own words. Status, headers and the other
  members stay equal.
- **It rules out** Spring's older error body, its HTML error page and an error without a body.
- **What would reopen it:** a port whose callers read the older body and cannot change.
