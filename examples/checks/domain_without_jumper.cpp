// The domain of the examples knows no framework (P-02). This file builds without the jumper include path.
#include "shop/shop.hpp"
#include "sketches/clinic.hpp"

#if __has_include(<jumper/base/base.hpp>)
#error "the domain can see the framework: this file must build without the jumper include path"
#endif
