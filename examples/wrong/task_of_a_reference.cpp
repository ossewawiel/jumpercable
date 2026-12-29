// expect: jumper: a Task gives a value
#include <jumper/async/async.hpp>

#include <string>

class Names {
public:
    jumper::Task<std::string&> first() { // wrong
        co_return name_;
    }

private:
    std::string name_;
};
