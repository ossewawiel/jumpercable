#include <jumper/http/http.hpp>
void cancel(jumper::HttpClient& http) { http.send(jumper::Request{"DELETE", "http://orders:8080/orders/7"}); }
