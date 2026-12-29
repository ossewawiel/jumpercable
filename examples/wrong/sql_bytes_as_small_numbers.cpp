// expect: jumper: bytes are a std::vector<std::byte>
#include <jumper/sql/sql.hpp>

#include <vector>

void keep(jumper::SqlClient& db, const std::vector<unsigned char>& picture) {
    db.sql("insert into picture (data) values (:data)").param("data", picture).update(); // wrong
}
