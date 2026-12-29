# D-04. Where do type descriptions come from?

Closed 2026-12-24.

- **The owner's words:** "go with the field list, generator later if needed, but we make refelction work for us once 26 is widely adopted"
- **It means** a field list beside each type, checked by the compiler. A generator may write the same lists later.
- **C++26 reflection is planned, and not only allowed.** It becomes a second source for the same description when all three compilers ship
  it in a finished release and the supported floor reaches those releases. Existing field lists keep working.
- **What reflection cannot do:** find components in other files. The component list from D-05 stays.
- **It points D-23 to yes.** The C++26 test lane is what keeps this plan true until then.
