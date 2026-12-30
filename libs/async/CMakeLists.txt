jumper_add_library(async SOURCES src/engine.cpp src/pool.cpp src/scope.cpp src/waits.cpp DEPENDS base container
                   PRIVATE_DEPENDS jumper-log jumper_asio_headers)

if(JUMPER_BUILD_TESTS)
    jumper_add_test(async-test SOURCES tests/async_test.cpp LIBRARIES jumper::async jumper::app jumper_asio_headers)
    target_include_directories(async-test PRIVATE ${PROJECT_SOURCE_DIR}/libs)
endif()
