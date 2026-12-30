#include "settings.hpp"

#include <cstdlib>
#include <stdexcept>
#include <string_view>

namespace fruits {
namespace {

std::string variable(const char* name) {
#ifdef _WIN32
    char* value = nullptr;
    std::size_t size = 0;
    if (_dupenv_s(&value, &size, name) != 0) value = nullptr;
    const std::string made = value == nullptr ? "" : value;
    std::free(value);
#else
    const char* const value = std::getenv(name);
    const std::string made = value == nullptr ? "" : value;
#endif
    if (made.empty()) throw std::runtime_error(std::string("the setting ") + name + " is missing");
    return made;
}
std::string decoded(std::string_view text) {
    const auto digit = [](char one) { return one >= '0' && one <= '9' ? one - '0' : one >= 'a' && one <= 'f' ? one - 'a' + 10 : one >= 'A' && one <= 'F' ? one - 'A' + 10 : -1; };
    std::string made;
    for (std::size_t at = 0; at < text.size(); ++at) {
        if (text[at] != '%') {
            made += text[at];
            continue;
        }
        const int high = at + 2 < text.size() ? digit(text[at + 1]) : -1, low = high < 0 ? -1 : digit(text[at + 2]);
        if (low < 0) throw std::runtime_error("DATABASE_URL has a `%` that begins no letter");
        made += static_cast<char>(high * 16 + low);
        at += 2;
    }
    return made;
}

} // namespace

std::vector<std::string> arguments_of(int argc, char** argv) {
    std::vector<std::string> all(argv, argv + argc);
    const auto set = [&all](const char* key, const std::string& value) { all.push_back(std::string("--") + key + '=' + value); };
    set("server.port", variable("PORT"));
    set("jumper.datasource.hikari.maximum-pool-size", variable("DATABASE_POOL_SIZE"));
    set("jumper.datasource.hikari.connection-timeout", "5s"); // As the rivals have it.

    set("fruits.token.issuer", variable("TOKEN_ISSUER"));
    set("fruits.token.audience", variable("TOKEN_AUDIENCE"));
    set("fruits.token.public-key-file", variable("TOKEN_PUBLIC_KEY_FILE"));

    // Jumpercable reads these three by itself, and has a default for each. This service must not start without them.
    for (const char* const name : {"OTEL_EXPORTER_OTLP_ENDPOINT", "OTEL_SERVICE_NAME", "OTEL_TRACES_SAMPLER_ARG"}) variable(name);
    set("otel.traces.sampler", "parentbased_traceidratio");
    set("otel.metrics.exporter", "none");

    // `postgresql://user:password@host:port/database`. Jumpercable takes the user and the password as settings of their own,
    // and it has no TLS yet, so the address must say so.
    const std::string url = variable("DATABASE_URL");
    const std::size_t begin = url.find("://"), end = url.find('@');
    if (begin == std::string::npos || end == std::string::npos || end < begin + 3) throw std::runtime_error("DATABASE_URL has not the form postgresql://user:password@host:port/database");
    const std::string who = url.substr(begin + 3, end - begin - 3);
    const std::size_t colon = who.find(':');
    set("jumper.datasource.url", url.substr(0, begin + 3) + url.substr(end + 1) + "?sslmode=disable");
    set("jumper.datasource.username", decoded(who.substr(0, colon)));
    set("jumper.datasource.password", colon == std::string::npos ? "" : decoded(who.substr(colon + 1)));

    // Readiness follows the database, and answers within the second that the contract gives it.
    set("management.endpoint.health.group.readiness.include", "readinessState,db");
    set("jumper.health.timeout", "800ms");
    return all;
}

} // namespace fruits
