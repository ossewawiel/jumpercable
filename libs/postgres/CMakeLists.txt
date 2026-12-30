jumper_add_library(postgres SOURCES src/address.cpp src/driver.cpp src/values.cpp DEPENDS base container async sql
                   PRIVATE_DEPENDS jumper-log jumper_asio_headers jumper_libpq)

if(JUMPER_BUILD_TESTS)
    jumper_add_test(postgres-driver-test SOURCES tests/driver_test.cpp LIBRARIES jumper::postgres jumper::app jumper_asio_headers INSIDE)
    jumper_add_test(postgres-database-test SOURCES tests/database_test.cpp LIBRARIES jumper::postgres jumper::app jumper_asio_headers INSIDE)
    set_tests_properties(postgres-database-test PROPERTIES SKIP_RETURN_CODE 77)
endif()
