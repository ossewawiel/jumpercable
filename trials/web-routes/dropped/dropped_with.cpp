#include <jumper/http/http.hpp>
jumper::Response created() {
    jumper::Response answer{201};
    answer.with_header("location", "/orders/7");
    return answer;
}
