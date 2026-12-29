// A whole program, as a user writes it. program.py runs it. FAULTY and BROKEN plant faults.
#include <jumper/application.hpp>
#include "modules.hpp"
#include "shop.hpp"

void broken(jumper::Registry& app) { app.add<shop::Broken>(jumper::deps<shop::Orders>{}); }

int main(int argc, char** argv) {
#if defined(FAULTY)
    return jumper::run(argc, argv, store, orders, letters);
#elif defined(BROKEN)
    return jumper::run(argc, argv, clock, store, orders, broken);
#else
    return jumper::run(argc, argv, clock, store, orders, mail, letters);
#endif
}
