jumper_add_library(ops SOURCES src/health.cpp DEPENDS base container PRIVATE_DEPENDS jumper-app jumper-async jumper-http jumper-json jumper-log jumper-web)

if(JUMPER_BUILD_TESTS)
    jumper_add_test(ops-test SOURCES tests/health_test.cpp LIBRARIES jumper::ops jumper::app jumper::web jumper::log jumper_asio_headers)
endif()
