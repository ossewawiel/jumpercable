// The same program, with its list and its libraries in another order each time. program.py compares what they print.
#include <jumper/application.hpp>
#include "starters.hpp"
using namespace starters;

int main(int argc, char** argv) {
#if ORDER == 1
    return jumper::run(argc, argv, storage, files, mail, web, metrics, health, orders);
#elif ORDER == 2
    return jumper::run(argc, argv, orders, health, metrics, web, mail, files, storage);
#elif ORDER == 3
    return jumper::run(argc, argv, web, storage, orders, metrics, files, health, mail);
#else
    return jumper::run(argc, argv, own_store, health, files, orders, storage, mail);
#endif
}
