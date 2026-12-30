jumper_add_library(base SOURCES src/clock.cpp src/context.cpp src/error.cpp src/fields.cpp src/text.cpp src/version.cpp)

if(JUMPER_BUILD_TESTS)
    jumper_add_test(base-version-test SOURCES tests/version_test.cpp LIBRARIES jumper::base)
    jumper_add_test(base-test SOURCES tests/base_test.cpp LIBRARIES jumper::base)
    target_include_directories(base-test PRIVATE ${PROJECT_SOURCE_DIR}/libs)
endif()
