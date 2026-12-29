// expect: jumper: this Response is dropped
#include <jumper/http/http.hpp>

jumper::Response created(long long id) {
    jumper::Response answer{201};
    answer.with_header("location", "/orders/" + std::to_string(id)); // wrong
    return answer;
}
