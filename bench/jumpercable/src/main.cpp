#include "fruit_api.hpp"
#include "settings.hpp"

#include <jumper/async/async.hpp>
#include <jumper/ops/ops.hpp>
#include <jumper/postgres/postgres.hpp>
#include <jumper/web/web.hpp>

#include <cstdio>
#include <exception>

// The token check and the traces are the next stage of the slice. Until then PUT asks for no token.
int main(int argc, char** argv) {
    std::vector<std::string> given;
    try {
        given = fruits::arguments_of(argc, argv);
    } catch (const std::exception& failed) {
        std::fprintf(stderr, "%s\n", failed.what());
        return 1;
    }
    std::vector<char*> all;
    for (std::string& one : given) all.push_back(one.data());
    all.push_back(nullptr);
    return jumper::run(static_cast<int>(given.size()), all.data(), jumper::starters::async, jumper::starters::web, jumper::starters::ops, jumper::starters::sql, jumper::starters::postgres, fruits::fruit_api);
}
