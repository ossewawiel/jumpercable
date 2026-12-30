// The driver for PostgreSQL, on the client library of PostgreSQL. For the library's own sources only.
#pragma once

#include <jumper/async/async.hpp>
#include <jumper/sql/driver.hpp>

#include <string>
#include <string_view>
#include <vector>

namespace jumper::detail {

class postgres_driver final : public SqlDriver {
public:
    std::string_view name() const noexcept override { return "postgresql"; }
    SqlDialect dialect() const noexcept override;
    std::vector<Fault> check(const SqlAddress& address) const override;
    Task<SqlOpened> open(SqlAddress address) override;
};

} // namespace jumper::detail
