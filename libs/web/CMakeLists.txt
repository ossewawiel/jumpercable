jumper_add_library(web SOURCES src/problem.cpp src/router.cpp src/take.cpp src/trace.cpp DEPENDS base container async json http
                   PRIVATE_DEPENDS jumper-net jumper-log jumper_asio_headers)

if(JUMPER_BUILD_TESTS)
    jumper_add_test(web-test SOURCES tests/web_test.cpp LIBRARIES jumper::web jumper::app jumper_asio_headers)
    target_include_directories(web-test PRIVATE ${PROJECT_SOURCE_DIR}/libs)
endif()
