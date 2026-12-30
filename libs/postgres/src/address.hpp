// The address of a PostgreSQL database, and what the client library is told. For the library's own sources only.
#pragma once

#include <jumper/base/error.hpp>
#include <jumper/sql/driver.hpp>

#include <string>
#include <string_view>
#include <vector>

namespace jumper::detail {

struct postgres_address {
    std::string host; // Without the brackets of an IPv6 address.
    std::string port = "5432";
    std::string database;
    std::string application_name;
    std::vector<Fault> faults; // Each has JUMPER-SQL-0016. With one, nothing else counts. None repeats the address.
};
postgres_address read_postgres_address(const SqlAddress& address);

// True for 127.x.x.x and ::1. A name is no address: a table of names on this machine could send it anywhere.
bool is_this_computer(std::string_view ip) noexcept;

// Every parameter that the client library knows, as one connection string: what is not decided here has the library's
// own default, and no variable of the environment counts. `ips` has one or more addresses of the host.
std::string postgres_connection_string(const postgres_address& address, const std::vector<std::string>& ips, const std::string& username, const std::string& password);

} // namespace jumper::detail
