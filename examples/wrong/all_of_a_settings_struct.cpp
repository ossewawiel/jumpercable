// expect: jumper: All<...> collects components, not settings
// A collection would hand out every set of settings as a struct that anybody can change. Name each set with its tag.
#include "shop/shop_fields.hpp"

#include <jumper/container/container.hpp>

class Retriers {
public:
    explicit Retriers(jumper::All<shop::RetrySettings> every);
};

void retrying(jumper::Registry& app) {
    app.settings<shop::RetrySettings>("retry");
    app.add<Retriers>(jumper::deps<jumper::All<shop::RetrySettings>>{}); // wrong
}
