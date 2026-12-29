# D-37. What does an error carry, and what does a result look like?

Proposed 2026-12-27 by the designer of issue #13, and changed on 2026-12-27 after the first review. Not closed: only the owner closes a decision.

D-06 says: exceptions by default, and a result where the caller decides. This record gives both a shape.

- **The proposal, for the error:** `jumper::Error` is one class. It holds a code, a reason and a list of faults. `report()` gives one line for each
  fault, with the code first (ERR-03). A derived class such as `jumper::StartupFailed` adds a name to catch, and no data.
- **A fault is data.** It holds a code, a reason, a fix, a first place, and a list of details. A detail is a name, a value and a place: `key`,
  `value`, `source`, `rule` for a setting (CFG-05), and `wanted`, `wanted_by`, `candidate`, `related`, `starter` for the wiring (CTR-02,
  CTR-03). The comment of each code lists the names of its details. *The reason:* a contract that asks for "both lines" or for "key, value, source
  and rule" must be testable without taking a text apart, and a tool reads the same data as JSON.
- **The reason for one class:** one start reports many faults at once (P-04, CTR-05, CFG-05). An error with no data of its own can be copied into a
  `Result` and thrown again without losing anything.
- **The proposal, for the code:** `jumper::Code` is built only from a string literal, and the compiler checks its letters. An application writes its own
  codes the same way, with its own first word: `SHOP-ORD-0001`.
- **The proposal, for the result:** `jumper::Result<T, E = jumper::Error>` has the member names of `std::expected`: `has_value`, `value`, `error`,
  `value_or`, `*` and `->`. Three things differ, and each one is stricter:
  1. `*` and `->` on a result without a value throw. In `std::expected` they are undefined behaviour.
  2. On a temporary result, `value()`, `*` and `error()` return the object itself, not a reference to it. A temporary has no `->`. So
     `const Order& o = find(id).value();` keeps a live object. The same holds for `faults()` and `reason()` of a temporary error, so a loop over
     `find(id).error().faults()` is safe. The trials found that only Clang warns about such a dangling reference.
  3. The type is `[[nodiscard]]` with a sentence.
- **Why not `std::expected` itself:** it is C++23, and a user's code is C++20 (D-11).
- **What it costs if we are wrong:** a user who knows `std::expected` expects `*result` to be free of checks, and pays one branch. `find(id)->name`
  does not compile, and the user writes `find(id).value().name`. A user who wants more data in an exception cannot add it to `jumper::Error`, and
  throws a class of their own. A new kind of detail is an addition. A new member of `Fault` is not, so the struct must be right before 0.1.
- **It rules out** an error class for each module, error codes as an enum, and `std::error_code`.
- **Where it shows:** `libs/base/include/jumper/base/error.hpp`, `result.hpp`, `examples/return-an-error.cpp`, sketch 7 of `examples/sketches/config.cpp`.
