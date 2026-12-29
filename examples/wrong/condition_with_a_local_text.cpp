// expect: text_in_quotes
// The library keeps the pointer, and the array is gone when the function returns. Write the key as a string literal.
#include "shop/shop.hpp"

#include <jumper/container/container.hpp>

void stores(jumper::Registry& app) {
    const char key[] = "store.memory";
    app.add<shop::MemoryStore>().as<shop::Store>().when(jumper::property(key)); // wrong
}
