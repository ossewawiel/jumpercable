#include <jumper/http/http.hpp>
jumper::Task<> warm(jumper::AwaitingHttpClient& http) { co_await http.get("http://orders:8080/orders/7"); }
