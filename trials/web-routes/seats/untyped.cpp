// Compile this one with -fno-rtti, or with /GR- in Visual Studio.
#include "untyped.hpp"

struct Hidden final : Untyped {
    int number() override { return 2; }
};
Untyped& untyped() {
    static Hidden one;
    return one;
}
