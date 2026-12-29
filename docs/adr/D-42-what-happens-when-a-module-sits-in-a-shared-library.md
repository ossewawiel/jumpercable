# D-42. What happens when a module sits in a shared library?

Proposed 2026-12-27 by the designer of issue #13, and changed on 2026-12-27 after the first review. Not closed: only the owner closes a decision.

The library tells types apart by the address of one variable for each type. The container trial found that this address is not the same in every
shared library, and that the fault can pass without a message: one type then looks like two, and a component is "missing" although it is there.

- **The proposal:** modules and starters are linked statically into the program. That is the only supported way.
- **What the library can see:** each program and each shared library can hold one more variable, the image mark. Every line that adds a component
  records the address of the mark that its own file sees. Two different addresses in one application mean that the types may be split too, and the
  start fails with `JUMPER-CTR-0007` and the name of the module.
- **What it cannot see:** where the loader joins the variables of all images into one, the marks are equal and nothing is refused. Linux does that
  for symbols with default visibility. The types are joined there in the same way, so such a program works. It is still not supported: one build
  flag (`-fvisibility=hidden`) changes it. On Windows every DLL has its own variables, and the check always fires.
  The first text of this record said that the library "refuses anything else". That was too strong.
- **The reason:** a static link is what D-15 already describes: one link target for each starter, named in `main`. A fault that is loud at the start is
  better than a wrong graph.
- **What it costs if we are wrong:** a house that ships parts of one application as plug-in libraries cannot put modules into them. It can still build
  the objects in the plug-in and hand them over with `Application::provide`. Allowing shared libraries later means that one shared Jumpercable
  library exports the identity of every type, which is a change behind the headers and not in them.
- **It rules out** type identity by `typeid` or by name. D-05 and the trial already ruled those out: they need RTTI or they break on two types with one name.
- **Where it shows:** `libs/base/include/jumper/base/type.hpp`, `libs/container/include/jumper/container/container.hpp`.
