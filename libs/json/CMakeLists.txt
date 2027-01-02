jumper_add_library(json SOURCES src/parse.cpp src/read.cpp src/value.cpp src/write.cpp DEPENDS base)

if(JUMPER_BUILD_TESTS)
    jumper_add_test(json-test SOURCES tests/json_test.cpp LIBRARIES jumper::json)
endif()
