jumper_add_library(http SOURCES src/message.cpp src/reader.cpp src/server.cpp DEPENDS base container async json
                   PRIVATE_DEPENDS jumper-net jumper-log jumper_asio_headers)

if(JUMPER_BUILD_TESTS)
    jumper_add_test(http-reader-test SOURCES tests/reader_test.cpp LIBRARIES jumper::http)
    jumper_add_test(http-server-test SOURCES tests/server_test.cpp LIBRARIES jumper::http jumper::app jumper_asio_headers)
    target_include_directories(http-reader-test PRIVATE ${PROJECT_SOURCE_DIR}/libs)
    target_include_directories(http-server-test PRIVATE ${PROJECT_SOURCE_DIR}/libs)
endif()
