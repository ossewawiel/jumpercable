// list your starters and modules
#include <jumper/application.hpp>
struct Store {}; struct Orders {};
void mail(jumper::Parts&) {}
int main(int argc, char** argv) { return jumper::run(argc, argv, mail); }
