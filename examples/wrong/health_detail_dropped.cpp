// expect: jumper: with(...) gives a new Health
#include <jumper/ops/ops.hpp>

jumper::Health ask(long long free_bytes) {
    jumper::Health health = jumper::Health::up();
    health.with("free_bytes", free_bytes); // wrong
    return health;
}
