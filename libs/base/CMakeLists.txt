jumper_add_library(base SOURCES src/version.cpp)

if(JUMPER_BUILD_TESTS)
    jumper_add_test(base-version-test SOURCES tests/version_test.cpp LIBRARIES jumper::base)
endif()
