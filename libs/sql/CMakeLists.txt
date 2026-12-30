jumper_add_library(sql SOURCES src/client.cpp src/driver.cpp src/pool.cpp src/read.cpp src/statement.cpp DEPENDS base container async
                   PRIVATE_DEPENDS jumper-log jumper-ops jumper_asio_headers)

if(JUMPER_BUILD_TESTS)
    jumper_add_test(sql-statement-test SOURCES tests/statement_test.cpp LIBRARIES jumper::sql)
    jumper_add_test(sql-pool-test SOURCES tests/pool_test.cpp LIBRARIES jumper::sql jumper::app jumper_asio_headers)
    target_include_directories(sql-statement-test PRIVATE ${PROJECT_SOURCE_DIR}/libs)
    target_include_directories(sql-pool-test PRIVATE ${PROJECT_SOURCE_DIR}/libs)
endif()
