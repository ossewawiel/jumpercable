# D-40. How does a module name what a constructor takes, and what may a tag do?

Proposed 2026-12-27 by the designer of issue #13, and changed on 2026-12-27 after each of three reviews. Closed in part on 2026-12-28: only the points directly under the owner's answer. The rest is still a proposal, and only the owner closes it.

**The owner's answer, 2026-12-28:** "Ja vir al sewe, en ek teken" (yes to all seven, and I sign).

- Some faults show only after the first repair. CTR-05 has its new wording. The wording for CTR-02 is still a proposal.

D-05 chose a registry with listed dependencies. The container trial left three questions and four demands. This record answers them.

- **The line.** `app.add<Orders>(jumper::deps<Store, OrderSettings>{})`. The list holds plain types, in the order of the constructor. An entry may also
  be `jumper::tagged<Tag, T>` or `jumper::All<T>`. There is one way to write it: `app.add<Orders, Store>()` does not compile, and says so.
- **Stricter than C++.** The list fits only when each component reaches its parameter as a reference to itself or to one of its base classes.
  - A constructor that takes `const Other&`, where `Other` converts from the component, does not fit. C++ would build a temporary, and the component
    would keep a reference to it.
  - A constructor that takes a component by value does not fit. The copy would not see what the application does to the real one.
  - A struct with a field list is a settings struct. It fits as `const T&` and by value, and not as `T&`: nobody changes the settings of another.
    That holds with a tag and without one, in a constructor and in a making function.
  **The limit for settings:** only a file that includes the field list can know that a struct has one. A file that adds a component without the list
  treats the struct as a component, and a constructor with a `T&` compiles there. The compiler cannot see that. So each line that adds a component
  records, for each entry of `deps`, whether its file saw a list. When the start finds "no list" for a type that is a settings struct, it reports
  `JUMPER-BASE-0003` with the file and the line. The mistake is found by the start and by `--jumper-check`, and not by the compiler.
  **`jumper::All<T>` collects components, not settings.** An `All<T>` hands out each T as `T&`, so an `All` of a settings struct would let anybody
  change every set of settings. With the field list in sight it does not compile, and the sentence says to name each settings struct with its tag.
  Without the list the start refuses it, as above.
  The second design let the answer change the type inside the library, so one program could hold two definitions of it. Now the answer is part
  of the type of everything that depends on it, and what the container looks for is the same in every file.
  **The limit of the test:** a class that is only declared in the file of the module cannot be tested for "by value", so that one mistake passes
  there. The first design claimed to refuse a component by value, and it did not.
  *The cost if we are wrong:* a constructor that wants its own copy of a component is refused. The user writes a making function for it.
- **A making function** is a lambda that captures nothing: `app.add<Greeter>(deps<GreeterSettings>{}, [](const GreeterSettings& s) { return Greeter{s.words}; })`.
  It serves a constructor that takes values, and a class that is chosen while the program starts. It returns the component, or a `std::unique_ptr`.
  When it returns a class derived from the one in the brackets, that one needs a virtual destructor, or the line does not compile. An empty pointer
  fails the start with `JUMPER-CTR-0008`.
- **Every component whose conditions hold is built,** also one that nobody needs, as in Spring. A component with only a start function relies on it.
- **The order.** Components are built in the order of their needs. Two that do not need each other are built in the order of their class names. Two
  of one class are built in the order of their tags, and then of the places in the source where they were added. So the
  order is the same in every run, and it does not follow the order of the lines (CTR-01). `jumper::All<T>` and the listeners of an event use the same
  order. It carries no meaning: where an order matters, the interface has a function that gives a number, and the class that takes the `All<T>` sorts.
  Spring's `@Order` has no other form. *The cost if we are wrong:* a starter with filters must put a number into its interface. A call
  `.order(n)` on the result of `add` is an addition.
- **An order without a use.** A component that must only come after another one lists it in `deps` and takes it without a name:
  `Reports(Store& store, Migrations&)`. The need alone puts it later, in the build and in each phase. Two fresh agents kept an unused reference for
  this, and a build with warnings as errors refuses that.
- **CTR-02 needs other words.** A type that nobody added has no line, and C++20 cannot say where a class is defined.
  **Proposed wording:** "A missing dependency names the wanted type, the component that wants it with its source line, a related component with its
  line when there is one, and the starter that supplies it when one is known." A related component is a replaced default, or one that a condition
  kept away.
- **CTR-05 has a limit.** A circle behind another fault can appear after the first repair.
  **CTR-05 now says:** "One run reports every missing and every ambiguous dependency, and at least one cycle for each group of components that
  depend on each other. A fault that hides behind another one shows after the first repair."
- **A need without a tag may get a tagged component, when it is the only one.** As in Spring. *The cost:* a plain `Store` can turn out to be the archive.
  The graph shows it (CTR-10).
- **A tag plays no part when a user's component replaces a default.** As in Spring. A starter that needs two components of one type gives each its own
  interface or adds them without `add_default`. *The cost if we are wrong:* a starter with a main store and an archive as two defaults of one type
  loses both when the user replaces one. A default for a tagged type is an addition.
- **No lookup by type.** `app.get<T>()` does not compile, and the sentence says to name the type in `jumper::deps` (P-01).
- **`app.routes(...)` in `02-architecture.md` cannot be a function of the registry,** because jumper-container does not know jumper-web. A first
  sketch of job #14 wrote it as a function of jumper-web that adds one component, with the public calls only.
  **Proposed wording for the example in `02-architecture.md`:**
  `jumper::routes(app, jumper::deps<OrderService>{}, [](jumper::Router& r, OrderService& svc) { ... });`
- **Not in 0.1:** a factory dependency (CTR-09) and decorators. Each arrives as a new entry kind or a new header, and `add` stays as it is.
- **Rows for the map:** `@Order`. It is in section 7 of `01-spring-map.md`.
- **Where it shows:** `libs/container/include/jumper/container/container.hpp`, `examples/wire-a-service.cpp`, `examples/wrong/deps_do_not_match.cpp`,
  `examples/wrong/dependency_through_a_conversion.cpp`, `examples/wrong/component_by_value.cpp`, `examples/wrong/settings_by_reference.cpp`,
  `examples/wrong/made_without_a_virtual_destructor.cpp`, `examples/wrong/settings_changed_by_a_making_function.cpp`, `examples/wrong/all_of_a_settings_struct.cpp`, and sketches 18 and 19 in
  `examples/sketches/container.cpp`.
