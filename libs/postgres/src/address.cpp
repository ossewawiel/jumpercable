#include "address.hpp"

#include "base/src/text.hpp"

#include <libpq-fe.h>

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <new>
#include <optional>
#include <utility>

namespace jumper::detail {
namespace {

// Takes the `%` out. False: two digits are missing, or the byte is a zero.
bool unescape(std::string& text) {
    std::string plain;
    for (std::size_t at = 0; at < text.size(); ++at) {
        if (text[at] != '%') {
            plain += text[at];
            continue;
        }
        const int high = at + 2 < text.size() ? hex_digit(text[at + 1]) : -1, low = high < 0 ? -1 : hex_digit(text[at + 2]);
        if (low < 0 || high * 16 + low == 0) return false;
        plain += static_cast<char>(high * 16 + low);
        at += 2;
    }
    text = std::move(plain);
    return true;
}
bool is_set(const char* variable) {
#ifdef _MSC_VER
    std::size_t length = 0;
    return getenv_s(&length, nullptr, 0, variable) == 0 && length != 0;
#else
    return std::getenv(variable) != nullptr;
#endif
}
void quoted(std::string& to, std::string_view name, std::string_view value) {
    (to += name) += "='";
    for (const char one : value) {
        if (one == '\'' || one == '\\') to += '\\';
        to += one;
    }
    to += "' ";
}

} // namespace

postgres_address read_postgres_address(const SqlAddress& address) {
    postgres_address made;
    const auto fault = [&made](const char* key, const char* why, std::string reason, std::string fix, const char* variable = nullptr) {
        std::vector<Fault::Detail> details{{"key", key, {}}, {"driver", "postgresql", {}}, {"why", why, {}}};
        if (variable != nullptr) details.push_back({"variable", variable, {}});
        made.faults.push_back({codes::datasource_refused, std::move(reason), std::move(fix), {}, std::move(details)});
    };
    constexpr const char *url = "jumper.datasource.url", *form = "write postgresql://host:port/database";
    if (is_set("PGSERVICE"))
        fault(url, "environment", "the variable PGSERVICE is set. PostgreSQL's client library follows it, whatever the settings say.", "start the program without PGSERVICE", "PGSERVICE");
    if (address.username.empty()) fault("jumper.datasource.username", "part", "the user name is empty.", "set jumper.datasource.username");
    if (address.username.find('\0') != std::string::npos || address.password.find('\0') != std::string::npos)
        fault("jumper.datasource.password", "form", "the user name or the password holds a zero byte.", {});

    std::string_view rest = address.url;
    if (rest.starts_with("postgresql://")) rest.remove_prefix(13);
    else if (rest.starts_with("postgres://")) rest.remove_prefix(11);
    else {
        fault(url, "form", "the address of the database is no address of PostgreSQL.", form);
        return made;
    }
    // A `?` or a `/` in a password would hide the `@`, so an `@` counts wherever it stands before the last part.
    if (rest.find('@') != std::string_view::npos) {
        fault(url, "password", "the address of the database holds a user name or a password.", "set jumper.datasource.username and jumper.datasource.password instead");
        return made;
    }
    const std::size_t question = rest.find('?');
    std::string_view parameters = question == std::string_view::npos ? std::string_view{} : rest.substr(question + 1);
    rest = rest.substr(0, question);
    const std::size_t slash = rest.find('/');
    if (slash != std::string_view::npos) made.database = rest.substr(slash + 1);
    std::string_view server = rest.substr(0, slash), port;
    bool is_form = true;
    if (server.starts_with('[')) {
        const std::size_t end = server.find(']');
        is_form = end != std::string_view::npos && (end + 1 == server.size() || server[end + 1] == ':');
        if (is_form) made.host = server.substr(1, end - 1), port = server.substr(end + 1);
    } else {
        const std::size_t colon = server.find(':');
        made.host = server.substr(0, colon);
        if (colon != std::string_view::npos) port = server.substr(colon);
    }
    if (port.starts_with(':')) {
        const auto number = read_whole(port.substr(1));
        is_form = is_form && number && !number->negative && number->size >= 1 && number->size <= 65535;
        if (is_form) made.port = std::to_string(number->size);
    }
    if (server.find(',') != std::string_view::npos) fault(url, "form", "the address of the database names several hosts.", form);
    else if (!is_form || !unescape(made.host) || !unescape(made.database) || made.database.find('/') != std::string::npos || made.host.find(',') != std::string::npos)
        fault(url, "form", "the address of the database cannot be read.", form);
    else if (made.host.empty()) fault(url, "part", "the address of the database names no host.", form);
    else if (made.host.starts_with('/')) fault(url, "form", "the address of the database names a folder where a host belongs.", form);
    else if (made.database.empty()) fault(url, "part", "the address of the database names no database.", form);

    bool said_how = false;
    while (!parameters.empty()) {
        const std::size_t end = parameters.find('&');
        const std::string_view one = parameters.substr(0, end);
        parameters = end == std::string_view::npos ? std::string_view{} : parameters.substr(end + 1);
        const std::size_t equals = one.find('=');
        const std::string_view name = one.substr(0, equals);
        std::string value(equals == std::string_view::npos ? std::string_view{} : one.substr(equals + 1));
        if (!unescape(value)) fault(url, "form", "a parameter of the address of the database cannot be read.", {});
        else if (name == "application_name") made.application_name = std::move(value);
        else if (name == "sslmode" && value == "disable") said_how = true;
        else if (name == "sslmode" || name == "sslrootcert")
            said_how = true, fault(url, "parameter", "the thin slice has no TLS: the driver takes no " + std::string(name) + " but `sslmode=disable`.", "add ?sslmode=disable");
        // The name is not repeated: a password with a `?` in it could stand there.
        else fault(url, "parameter", "the address of the database has a parameter that this driver does not know.", "it knows sslmode, sslrootcert and application_name");
    }
    // Without `sslmode` the header promises encryption where the server has it. This build has none, and says so aloud.
    if (!said_how) fault(url, "parameter", "the thin slice has no TLS, and the address of the database does not say that it needs none.", "add ?sslmode=disable");
    return made;
}

bool is_this_computer(std::string_view ip) noexcept { return ip == "::1" || (ip.starts_with("127.") && std::count(ip.begin(), ip.end(), '.') == 3); }

std::string postgres_connection_string(const postgres_address& address, const std::vector<std::string>& ips, const std::string& username, const std::string& password) {
    std::string hosts, numbers;
    for (const std::string& ip : ips) {
        hosts += (hosts.empty() ? "" : ",") + address.host;
        numbers += (numbers.empty() ? "" : ",") + ip;
    }
    // Plain text only where nobody can get it on the way. Without TLS that is this computer.
    const bool plain = std::all_of(ips.begin(), ips.end(), is_this_computer);
    const auto decided = [&](std::string_view name) -> std::optional<std::string> {
        if (name == "host") return hosts;
        if (name == "hostaddr") return numbers;
        if (name == "port") return address.port;
        if (name == "dbname") return address.database;
        if (name == "user") return username;
        if (name == "password") return password;
        if (name == "passfile") return "there is no such file";
        if (name == "application_name") return address.application_name;
        if (name == "client_encoding") return "UTF8";
        if (name == "options") return "-c TimeZone=UTC -c DateStyle=ISO,YMD -c standard_conforming_strings=on";
        if (name == "sslmode" || name == "gssencmode" || name == "sslcertmode") return "disable";
        if (name == "connect_timeout") return "0"; // The pool has the limit.
        if (name == "require_auth") return plain ? "password,md5,scram-sha-256,none" : "md5,scram-sha-256,none";
        return std::nullopt;
    };
    const std::unique_ptr<PQconninfoOption, void (*)(PQconninfoOption*)> known(PQconndefaults(), PQconninfoFree);
    if (!known) throw std::bad_alloc{};
    std::string all;
    for (const PQconninfoOption* one = known.get(); one->keyword != nullptr; ++one) {
        const std::string_view name = one->keyword;
        if (name == "service") continue; // An empty one fails the connection.
        if (const auto value = decided(name)) quoted(all, name, *value);
        else if (one->envvar == nullptr) continue; // Nothing but the program can set it.
        else quoted(all, name, one->compiled != nullptr ? one->compiled : "");
    }
    return all;
}

} // namespace jumper::detail
