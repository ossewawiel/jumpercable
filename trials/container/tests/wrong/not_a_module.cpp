// list your modules. A module is a function
#include <jumper/application.hpp>
struct Orders {};
int main(int argc, char** argv) { return jumper::run(argc, argv, Orders{}); }
