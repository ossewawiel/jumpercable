# Trial 2. Not part of the library: nothing may build on it.
#   cmake -S trials/container -B build/container -G Ninja && cmake --build build/container && ctest --test-dir build/container
cmake_minimum_required(VERSION 3.28)
project(trial-container LANGUAGES CXX)
set(JUMPER_WARNINGS_AS_ERRORS ON)
include(../../cmake/JumperToolchain.cmake)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
link_libraries(jumper_build_flags)

# The library: C++23 inside.
add_library(container STATIC src/graph.cpp src/report.cpp src/application.cpp)
target_include_directories(container PUBLIC include)
set_target_properties(container PROPERTIES CXX_STANDARD 23)

# The user: C++20. The modules sit in a static library, where a linker may drop what nobody names (TL-04).
set(CMAKE_CXX_STANDARD 20)
enable_testing()
add_library(modules STATIC tests/module_store.cpp tests/module_orders.cpp tests/module_mail.cpp)
target_link_libraries(modules PUBLIC container)
add_executable(works tests/works.cpp)
target_link_libraries(works PRIVATE modules)
add_test(NAME works COMMAND works)
foreach(kind GOOD FAULTY BROKEN)
    add_executable(program-${kind} tests/program.cpp)
    target_compile_definitions(program-${kind} PRIVATE ${kind})
    target_link_libraries(program-${kind} PRIVATE modules)
endforeach()
add_test(NAME program COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tests/program.py
    $<TARGET_FILE:program-GOOD> $<TARGET_FILE:program-FAULTY> $<TARGET_FILE:program-BROKEN>)

# The domain builds without our include path (P-02).
file(WRITE ${CMAKE_BINARY_DIR}/domain.cpp "#include \"shop.hpp\"\n#if __has_include(<jumper/registry.hpp>)\n#error \"the domain can see the framework\"\n#endif\n")
add_library(domain OBJECT ${CMAKE_BINARY_DIR}/domain.cpp)
target_include_directories(domain PRIVATE tests)

# Each of these must fail to compile, and with the words in its first line.
file(GLOB wrong CONFIGURE_DEPENDS tests/wrong/*.cpp)
foreach(file IN LISTS wrong)
    get_filename_component(name ${file} NAME_WE)
    file(STRINGS ${file} words LIMIT_COUNT 1)
    string(REGEX REPLACE "^// *" "" words "${words}")
    if(MSVC)
        add_library(wrong-${name} OBJECT EXCLUDE_FROM_ALL ${file})
        target_link_libraries(wrong-${name} PRIVATE container)
        add_test(NAME wrong-${name} COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target wrong-${name} --config $<CONFIG>)
        set_tests_properties(wrong-${name} PROPERTIES RESOURCE_LOCK build)
    else()
        add_test(NAME wrong-${name} COMMAND ${CMAKE_CXX_COMPILER} -std=c++20 -fsyntax-only -I${CMAKE_CURRENT_SOURCE_DIR}/include ${file})
    endif()
    set_tests_properties(wrong-${name} PROPERTIES PASS_REGULAR_EXPRESSION "${words}")
endforeach()
