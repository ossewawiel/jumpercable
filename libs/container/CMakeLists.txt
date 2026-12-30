jumper_add_library(container SOURCES src/plan.cpp src/rows.cpp DEPENDS base)

if(JUMPER_BUILD_TESTS)
    jumper_add_test(container-test SOURCES tests/container_test.cpp LIBRARIES jumper::container)
    target_include_directories(container-test PRIVATE ${PROJECT_SOURCE_DIR}/libs)
endif()
