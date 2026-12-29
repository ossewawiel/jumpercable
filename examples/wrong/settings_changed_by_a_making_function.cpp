// expect: jumper: the listed dependencies do not match the parameters of the function that makes this component
// Settings are the same for every component, so nobody may change them, with a tag or without one. Take const shop::RetrySettings&.
#include "shop/shop_fields.hpp"

#include <jumper/container/container.hpp>

struct Slow;
class Backoff {
public:
    explicit Backoff(int attempts);
};

void retrying(jumper::Registry& app) {
    app.settings<shop::RetrySettings>("retry.slow").tag<Slow>();
    app.add<Backoff>(jumper::deps<jumper::tagged<Slow, shop::RetrySettings>>{}, [](shop::RetrySettings& retry) { return Backoff{++retry.attempts}; }); // wrong
}
