# D-90. How does the library reach the inside of three public classes?

Proposed 2027-01-02 by the designer of issue #26.
Closed 2027-01-02.

**The owner's answer, 2027-01-02:** "Yes merge it", to the question whether the owner signs all four parts of the header changes, with the new contract WEB-12, so that
pull request #28 can merge. Each part had a recommendation, its price, what speaks against it and the exact words.

- The three openings are as recommended.

Where the text below says "proposal" or "recommended", that is what the owner decided. A claim with † is still from memory: check it before
somebody builds on it.

These are rows 2, 3 and 4 of `docs/releases/0.1/thin-slice.md`, section 2.

- **The question.** In three places a module of the library must reach what a public class keeps private:
  - The container and the application read values through a `jumper::Config` that they get. Its state is private (row 2).
  - `jumper::run` gets a list whose length is known at run time. It builds the application with a public constructor, and then puts the list
    into the state of the application, which is private. It reads that state again to end the process when a stop is incomplete
    (`libs/app/src/run.cpp`, row 3).
  - The server starts the task of a connection on the loop of its socket. `jumper::TaskScope::start` picks the loop itself, and the state of a
    scope is private (row 4).
- **What the slice does.** An explicit template instantiation that names the private member. C++ allows it, and it is a trick: no reader of
  the header can see that anybody gets in, and a tool that checks access does not see it either.
- **What the headers already do elsewhere.** `EventLoops::state()` and `Request::state()` are public functions with the comment "For the
  library". They give a reference to a type that only the library sees inside.

## 1. The options

| | The way in | Its price |
|---|---|---|
| A | The trick, as in the slice | The header says "private" and the library gets in all the same |
| **B, recommended** | What the headers do already: a function `state()` "for the library" for the two classes whose state is wanted, and `friend` for the one function that fills the private state of an application | A user can call `state()`. He gets a reference to a type that he cannot look into, and can do nothing with it |
| C | `friend` for each inner class that needs the way in | The names of inner classes stand in a signed header, and each new one is a change to it |

**The recommendation is B.** Row 3 gets a `friend` and no `state()`. `jumper::run` needs the state too, as the other two do. The difference is
who asks: one function, which the header declares itself a few lines above. A `friend` lets that one in and adds no public name. The first
form of this record said that `jumper::run` needs a private constructor. That was wrong: it uses the state.


## 2. The exact words

| # | Header | The exact words, each added | The reason | The price |
|---|---|---|---|---|
| 1 | `config.hpp`, in `namespace detail` | "`struct config_state;` // The values and their sources. Only the library sees inside." | The type that `state()` gives | None |
| 2 | `config.hpp`, class `Config`, public | "`const detail::config_state& state() const noexcept;` // For the library." | Row 2 | One public function that a user must not need |
| 3 | `app.hpp`, class `Application`, private | "`friend int detail::run(int argc, const char* const* argv, std::initializer_list<detail::listed> list);` // For `jumper::run`." | Row 3 | None |
| 4 | `async.hpp`, class `TaskScope`, public | "`detail::scope_state& state() const noexcept { return *state_; }` // For the library." | Row 4. The same line as in `EventLoops` | One public function that a user must not need |

## 3. Not built yet

- `Config::state()` has no body: the state of a `Config` is whole only inside the library, so the body cannot stand in the header. Nothing calls
  it yet.
- The slice still uses its trick in the three places: `libs/config/src/config.cpp`, `libs/app/src/run.cpp` and `libs/async/src/scope.cpp`.
  The repair removes those lines, and gives `Config::state()` its one line.

## 4. The rest

- **The cost if we are wrong.** Nothing at run time. A function "for the library" that turns out to be not needed is removed with a signature.
- **What would reopen it.** A fourth place. Then C++20 modules, with which a library can hide such a function, are worth a look (D-12).
- **Rows for the map.** None: Spring has nothing of this kind that a user sees.
- **Where it shows.** `libs/config/include/jumper/config/config.hpp`, `libs/app/include/jumper/app/app.hpp`,
  `libs/async/include/jumper/async/async.hpp`.
