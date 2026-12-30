# It has no public header: jumper-http and the drivers are its only users (D-65).
jumper_add_library(net SOURCES src/listener.cpp src/stream.cpp DEPENDS async PRIVATE_DEPENDS jumper-log jumper_asio_headers)

if(JUMPER_BUILD_TESTS)
    jumper_add_test(net-test SOURCES tests/net_test.cpp LIBRARIES jumper::net jumper::async jumper-log jumper_asio_headers)
    target_include_directories(net-test PRIVATE ${PROJECT_SOURCE_DIR}/libs)
endif()
