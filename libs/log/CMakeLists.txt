jumper_add_library(log SOURCES src/log.cpp PRIVATE_DEPENDS jumper-base)

if(JUMPER_BUILD_TESTS)
    jumper_add_test(log-test SOURCES tests/log_test.cpp LIBRARIES jumper::log jumper::base INSIDE)
endif()
