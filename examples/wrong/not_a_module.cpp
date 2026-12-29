// expect: jumper: after argc and argv, list your starters and modules
#include "shop/shop.hpp"

#include <jumper/app/app.hpp>

int main(int argc, char** argv) {
    return jumper::run(argc, argv, shop::MemoryStore{}); // wrong
}
