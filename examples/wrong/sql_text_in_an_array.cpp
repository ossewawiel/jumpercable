// expect: is not a constant expression
// The program can change the array, so a value could become a part of the statement. Write the text in quotes.
#include <jumper/sql/sql.hpp>

#include <cstdio>

long long count(jumper::SqlClient& db, const char* name) {
    static char made[128];
    std::snprintf(made, sizeof made, "select count(*) from owners where last_name = '%s'", name);
    return db.sql(made).query<long long>().single(); // wrong
}
