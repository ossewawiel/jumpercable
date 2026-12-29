# Trial 1. Not part of the library: nothing may build on it.
#   cmake -S trials/descriptions -B build/descriptions -G Ninja && cmake --build build/descriptions && ctest --test-dir build/descriptions
cmake_minimum_required(VERSION 3.28)
project(trial-descriptions LANGUAGES CXX)
set(JUMPER_WARNINGS_AS_ERRORS ON)
include(../../cmake/JumperToolchain.cmake)
include(FetchContent)
FetchContent_Declare(glaze SYSTEM SOURCE_SUBDIR none
    URL https://github.com/stephenberry/glaze/archive/refs/tags/v9.1.0.tar.gz
    URL_HASH SHA256=55f8a675397c505f9bee6c160e1c26b0085868f185d04d7a7727531fdbff4bd4)
FetchContent_MakeAvailable(glaze)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

# The library: C++23 inside. Glaze is PRIVATE, so no user can include it.
add_library(descriptions STATIC src/values.cpp src/json.cpp src/settings.cpp src/rows.cpp)
target_include_directories(descriptions PUBLIC include)
target_include_directories(descriptions SYSTEM PRIVATE ${glaze_SOURCE_DIR}/include)
target_link_libraries(descriptions PRIVATE jumper_build_flags)
set_target_properties(descriptions PROPERTIES CXX_STANDARD 23)

# The user: C++20.
enable_testing()
add_executable(works tests/works.cpp tests/second_file.cpp)
target_link_libraries(works PRIVATE descriptions jumper_build_flags)
set_target_properties(works PROPERTIES CXX_STANDARD 20)
add_test(NAME works COMMAND works)

# Each of these must fail to compile, and with the words in its first line.
file(GLOB wrong CONFIGURE_DEPENDS tests/wrong/*.cpp)
foreach(file IN LISTS wrong)
    get_filename_component(name ${file} NAME_WE)
    file(STRINGS ${file} words LIMIT_COUNT 1)
    string(REGEX REPLACE "^// *" "" words "${words}")
    if(MSVC)
        add_library(wrong-${name} OBJECT EXCLUDE_FROM_ALL ${file})
        target_link_libraries(wrong-${name} PRIVATE descriptions jumper_build_flags)
        set_target_properties(wrong-${name} PROPERTIES CXX_STANDARD 20)
        add_test(NAME wrong-${name} COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target wrong-${name} --config $<CONFIG>)
        set_tests_properties(wrong-${name} PROPERTIES RESOURCE_LOCK build)
    else()
        add_test(NAME wrong-${name} COMMAND ${CMAKE_CXX_COMPILER} -std=c++20 -fsyntax-only -I${CMAKE_CURRENT_SOURCE_DIR}/include ${file})
    endif()
    set_tests_properties(wrong-${name} PROPERTIES PASS_REGULAR_EXPRESSION "${words}")
endforeach()
