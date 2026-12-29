# Trial 6. Not part of the library: nothing may build on it.
#   cmake -S trials/async-stop -B build/async-stop -G Ninja && cmake --build build/async-stop && ctest --test-dir build/async-stop
cmake_minimum_required(VERSION 3.28)
project(trial-async-stop LANGUAGES CXX)
set(JUMPER_WARNINGS_AS_ERRORS ON)
include(../../cmake/JumperToolchain.cmake)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
find_package(Threads REQUIRED)
link_libraries(jumper_build_flags Threads::Threads)

# The public headers are the real ones. Only what stands behind them is the trial's.
set(libs ${CMAKE_CURRENT_SOURCE_DIR}/../../libs)
include_directories(${libs}/base/include ${libs}/container/include ${libs}/async/include include)

# The library: C++23 inside.
add_library(behind STATIC src/error.cpp src/engine.cpp src/app.cpp)
set_target_properties(behind PROPERTIES CXX_STANDARD 23)

# The user: C++20.
set(CMAKE_CXX_STANDARD 20)
enable_testing()
add_executable(works tests/works.cpp)
target_link_libraries(works PRIVATE behind)
foreach(name stop_while_awaiting ignores_cancellation deadline children blocking test_clock context stop_with_limit server refusals scope_rules failures completion drain starve context_rules)
    add_test(NAME ${name} COMMAND works ${name})
    set_tests_properties(${name} PROPERTIES TIMEOUT 120)
endforeach()
