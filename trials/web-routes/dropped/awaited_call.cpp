#include <jumper/http/http.hpp>
jumper::Task<> cancel(jumper::AwaitingHttpClient& http) { co_await http.send(jumper::Request{"DELETE", "http://orders:8080/orders/7"}); }
