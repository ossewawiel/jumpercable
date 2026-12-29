// expect: jumper: every status is an answer
#include <jumper/http/http.hpp>

void cancel(jumper::HttpClient& http, long long id) {
    http.send(jumper::Request{"DELETE", "http://orders:8080/orders/" + std::to_string(id)}); // wrong
}
