cmake_minimum_required(VERSION 3.28)
project(jumpercable VERSION 0.0.1 LANGUAGES C CXX)

option(JUMPER_BUILD_TESTS "Build the tests" ${PROJECT_IS_TOP_LEVEL})
option(JUMPER_WARNINGS_AS_ERRORS "Treat warnings as errors" OFF)

include(cmake/JumperToolchain.cmake)
include(cmake/JumperLibrary.cmake)
include(cmake/JumperDependencies.cmake)

if(JUMPER_BUILD_TESTS)
    enable_testing()
endif()

foreach(module base config log container app async net json http web sql postgres migrate telemetry ops test)
    add_subdirectory(libs/${module})
endforeach()
if(JUMPER_BUILD_TESTS)
    add_subdirectory(examples)
    add_subdirectory(bench/jumpercable)
    add_subdirectory(bench/limits)
    jumper_require_tests()
endif()
